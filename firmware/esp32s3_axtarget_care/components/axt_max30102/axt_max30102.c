/*
 * Driver y procesamiento del MAX30102.
 *
 * Port de arduino/AxTargetUnoQPulsera/sketch/sketch.ino (bloques MAX30102),
 * conservando constantes, filtros y criterios de validez. Cambia el acceso al
 * bus (I²C de ESP-IDF con mutex) y el reloj interno: los tiempos se cuentan en
 * muestras, no con millis(), porque la FIFO se lee en ráfagas.
 */
#include "axt_max30102.h"

#include <math.h>
#include <string.h>
#include "axt_board.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#define REG_FIFO_WR   0x04
#define REG_FIFO_OVF  0x05
#define REG_FIFO_RD   0x06
#define REG_FIFO_DATA 0x07
#define REG_FIFO_CFG  0x08
#define REG_MODE_CFG  0x09
#define REG_SPO2_CFG  0x0A
#define REG_LED1_PA   0x0C
#define REG_LED2_PA   0x0D
#define REG_PART_ID   0xFF

#define MAX_PART_ID   0x15
#define MAX_LED_PA    0x3C
#define MS_POR_MUESTRA 10
#define FINGER_ON     50000u
#define FINGER_OFF    30000u
#define IR_SATURADO   250000u
#define SETTLE_MS     1500u
#define SPO2_A        110.0f
#define SPO2_B        25.0f
#define SPO2_VENTANAS_MIN 3
#define SPO2_PI_MIN   0.05f
#define SPO2_PI_MAX   20.0f

#define FIFO_CFG  0x5F   /* promedio ×4, rollover, aviso a 17 muestras */
#define SPO2_CFG  0x2F   /* 4096 nA, 400 sps, 411 us (18 bits) */
#define MODE_SPO2 0x03

static const char *TAG = "axt_max";

static axt_max_state_t s_state;
static bool s_dc_init;
static float s_ir_dc, s_red_dc, s_ir_lp, s_env, s_prev_sig;
static float s_ir_sq, s_red_sq, s_ir_sum, s_red_sum;
static uint16_t s_win_n;
static uint32_t s_muestras;
static uint32_t s_last_beat_t;
static uint32_t s_settle_until;
static uint32_t s_ibi[5];
static uint8_t s_ibi_n, s_ibi_idx, s_ibi_rechazos;
static float s_spo2_smooth;
static uint8_t s_spo2_validas;

static esp_err_t read_regs(uint8_t reg, uint8_t *data, size_t len)
{
    if (!axt_i2c_lock(100)) return ESP_ERR_TIMEOUT;
    esp_err_t err = axt_i2c_read_reg8(AXT_MAX30102_ADDR, reg, data, len);
    axt_i2c_unlock();
    return err;
}

static esp_err_t write_reg(uint8_t reg, uint8_t value)
{
    if (!axt_i2c_lock(100)) return ESP_ERR_TIMEOUT;
    esp_err_t err = axt_i2c_write_reg8(AXT_MAX30102_ADDR, reg, value);
    axt_i2c_unlock();
    return err;
}

const char *axt_max_error_text(axt_max_err_t err)
{
    switch (err) {
    case AXT_MAX_OK: return "ok";
    case AXT_MAX_ERR_SCL_BAJO: return "SCL pegada en bajo (corto o sensor desconectado)";
    case AXT_MAX_ERR_SCL_FORZADO: return "SCL forzada en alto por otra salida";
    case AXT_MAX_ERR_SDA_BAJO: return "SDA pegada en bajo (corto o SDA/SCL invertidos)";
    case AXT_MAX_ERR_SIN_ACK: return "no responde en 0x57: revisa 3V3, GND, SDA y SCL";
    case AXT_MAX_ERR_ID: return "responde en 0x57 pero el Part ID no es 0x15";
    case AXT_MAX_ERR_LECTURA: return "comunicación I²C inestable";
    case AXT_MAX_ERR_SIN_MUESTRAS: return "dejó de entregar muestras (¿se reinició?)";
    }
    return "?";
}

static void reset_algo(void)
{
    s_dc_init = false;
    s_ir_lp = 0;
    s_env = 0;
    s_prev_sig = 0;
    s_ir_sq = s_red_sq = s_ir_sum = s_red_sum = 0;
    s_win_n = 0;
    s_last_beat_t = 0;
    s_ibi_n = 0;
    s_ibi_idx = 0;
    s_ibi_rechazos = 0;
    s_spo2_smooth = 0;
    s_spo2_validas = 0;
    s_state.bpm = 0;
    s_state.spo2 = 0;
    s_state.quality = 0;
    s_state.valid = false;
}

static uint32_t ibi_mediana(void)
{
    uint32_t v[5];
    for (uint8_t i = 0; i < s_ibi_n; i++) v[i] = s_ibi[i];
    for (uint8_t i = 1; i < s_ibi_n; i++) {
        uint32_t x = v[i];
        int8_t j = (int8_t)(i - 1);
        while (j >= 0 && v[j] > x) {
            v[j + 1] = v[j];
            j--;
        }
        v[j + 1] = x;
    }
    return v[s_ibi_n / 2];
}

static void add_ibi(uint32_t d)
{
    if (s_ibi_n >= 3) {
        uint32_t med = ibi_mediana();
        if (d < med * 2 / 3 || d > med * 3 / 2) {
            if (++s_ibi_rechazos < 3) return;
            s_ibi_n = 0;
            s_ibi_idx = 0;
        }
    }
    s_ibi_rechazos = 0;
    s_ibi[s_ibi_idx] = d;
    s_ibi_idx = (uint8_t)((s_ibi_idx + 1) % 5);
    if (s_ibi_n < 5) s_ibi_n++;
    if (s_ibi_n >= 3) {
        uint32_t med = ibi_mediana();
        s_state.bpm = (int32_t)((60000u + med / 2) / med);
        s_state.valid = s_state.bpm > 0;
    }
}

static void update_quality(float pi)
{
    if (!s_state.finger) {
        s_state.quality = 0;
        return;
    }
    if (s_state.bpm <= 0) {
        s_state.quality = (s_env > 30.0f) ? 20 : 5;
        return;
    }
    float stability = 1.0f;
    if (s_ibi_n >= 3) {
        const uint32_t med = ibi_mediana();
        const uint32_t last = s_ibi[(s_ibi_idx + 4) % 5];
        if (med > 0) {
            stability = 1.0f - fabsf((float)last - (float)med) / (float)med;
            if (stability < 0.0f) stability = 0.0f;
        }
    }
    float q = 30.0f + pi * 30.0f + 40.0f * stability;
    if (q > 100.0f) q = 100.0f;
    s_state.quality = (uint8_t)q;
}

static void process_sample(uint32_t red, uint32_t ir)
{
    const uint32_t t = (++s_muestras) * MS_POR_MUESTRA;
    s_state.ir = ir;
    s_state.red = red;
    s_state.saturated = ir >= IR_SATURADO;

    if (!s_state.finger) {
        if (ir < FINGER_ON) return;
        reset_algo();
        s_state.finger = true;
        s_settle_until = t + SETTLE_MS;
    } else if (ir < FINGER_OFF) {
        reset_algo();
        s_state.finger = false;
        return;
    }

    if (!s_dc_init) {
        s_ir_dc = (float)ir;
        s_red_dc = (float)red;
        s_dc_init = true;
    }
    s_ir_dc += 0.02f * ((float)ir - s_ir_dc);
    s_red_dc += 0.02f * ((float)red - s_red_dc);

    const float ir_ac = (float)ir - s_ir_dc;
    const float red_ac = (float)red - s_red_dc;

    s_ir_lp += 0.25f * (ir_ac - s_ir_lp);
    const float sig = -s_ir_lp;

    if ((int32_t)(t - s_settle_until) < 0) {
        s_prev_sig = sig;
        return;
    }

    const float decayed = s_env * 0.995f;
    s_env = (sig > decayed) ? sig : decayed;
    const float thr = 0.5f * s_env;

    if (s_env > 30.0f && sig > thr && s_prev_sig <= thr && (t - s_last_beat_t) > 300) {
        if (s_last_beat_t != 0) {
            const uint32_t d = t - s_last_beat_t;
            if (d >= 333 && d <= 1500) add_ibi(d);
        }
        s_last_beat_t = t;
    }
    if (s_last_beat_t && (t - s_last_beat_t) > 3000) {
        s_last_beat_t = 0;
        s_ibi_n = 0;
        s_ibi_idx = 0;
        s_spo2_smooth = 0;
        s_spo2_validas = 0;
        s_state.bpm = 0;
        s_state.spo2 = 0;
        s_state.valid = false;
    }
    s_prev_sig = sig;

    s_ir_sq += ir_ac * ir_ac;
    s_red_sq += red_ac * red_ac;
    s_ir_sum += s_ir_dc;
    s_red_sum += s_red_dc;

    if (++s_win_n >= 200) {
        const float ir_rms = sqrtf(s_ir_sq / s_win_n);
        const float red_rms = sqrtf(s_red_sq / s_win_n);
        const float ir_mean = s_ir_sum / s_win_n;
        const float red_mean = s_red_sum / s_win_n;
        const float pi = (ir_mean > 0.0f) ? 100.0f * ir_rms / ir_mean : 0.0f;

        bool valida = ir_rms > 20.0f && red_rms > 20.0f && s_state.bpm > 0 && !s_state.saturated &&
                      pi >= SPO2_PI_MIN && pi <= SPO2_PI_MAX;
        float s = 0.0f;
        if (valida) {
            const float r = (red_rms / red_mean) / (ir_rms / ir_mean);
            s = SPO2_A - SPO2_B * r;
            if (s > 100.0f) s = 100.0f;
            valida = s >= 70.0f;
        }
        if (valida) {
            s_spo2_smooth = (s_spo2_smooth == 0.0f) ? s : 0.7f * s_spo2_smooth + 0.3f * s;
            if (s_spo2_validas < 255) s_spo2_validas++;
            s_state.spo2 = (s_spo2_validas >= SPO2_VENTANAS_MIN) ? (int32_t)(s_spo2_smooth + 0.5f) : 0;
        } else {
            s_spo2_validas = 0;
            s_spo2_smooth = 0.0f;
            s_state.spo2 = 0;
        }
        update_quality(pi);
        s_ir_sq = s_red_sq = s_ir_sum = s_red_sum = 0;
        s_win_n = 0;
    }
}

esp_err_t axt_max_init(void)
{
    uint8_t id = 0;
    esp_err_t err = read_regs(REG_PART_ID, &id, 1);
    if (err != ESP_OK) {
        s_state.ok = false;
        s_state.err = AXT_MAX_ERR_SIN_ACK;
        ESP_LOGW(TAG, "MAX30102 no responde: %s", axt_max_error_text(s_state.err));
        return err;
    }
    if (id != MAX_PART_ID) {
        s_state.ok = false;
        s_state.err = AXT_MAX_ERR_ID;
        ESP_LOGW(TAG, "Part ID 0x%02X (se esperaba 0x15)", id);
        return ESP_ERR_INVALID_VERSION;
    }

    if (write_reg(REG_MODE_CFG, 0x40) != ESP_OK) goto fail;   /* reset */
    uint8_t mode = 0x40;
    for (uint8_t i = 0; i < 20 && (mode & 0x40); i++) {
        vTaskDelay(pdMS_TO_TICKS(10));
        if (read_regs(REG_MODE_CFG, &mode, 1) != ESP_OK) mode = 0x40;
    }
    if (mode & 0x40) goto fail;

    if (write_reg(REG_FIFO_CFG, FIFO_CFG) != ESP_OK ||
        write_reg(REG_SPO2_CFG, SPO2_CFG) != ESP_OK ||
        write_reg(REG_LED1_PA, MAX_LED_PA) != ESP_OK ||
        write_reg(REG_LED2_PA, MAX_LED_PA) != ESP_OK ||
        write_reg(REG_FIFO_WR, 0) != ESP_OK ||
        write_reg(REG_FIFO_OVF, 0) != ESP_OK ||
        write_reg(REG_FIFO_RD, 0) != ESP_OK ||
        write_reg(REG_MODE_CFG, MODE_SPO2) != ESP_OK) {
        goto fail;
    }

    uint8_t chk[2] = {0};
    if (read_regs(REG_MODE_CFG, chk, 2) != ESP_OK) goto fail;
    if ((chk[0] & 0x07) != MODE_SPO2 || chk[1] != SPO2_CFG) goto fail;

    reset_algo();
    s_state.ok = true;
    s_state.err = AXT_MAX_OK;
    s_state.finger = false;
    ESP_LOGI(TAG, "MAX30102 listo en 0x%02X (100 Hz efectivos)", AXT_MAX30102_ADDR);
    return ESP_OK;

fail:
    s_state.ok = false;
    s_state.err = AXT_MAX_ERR_LECTURA;
    ESP_LOGW(TAG, "Configuración del MAX30102 fallida");
    return ESP_FAIL;
}

bool axt_max_poll(uint32_t now_ms)
{
    (void)now_ms;
    if (!s_state.ok) return false;

    uint8_t p[3] = {0};
    if (read_regs(REG_FIFO_WR, p, sizeof(p)) != ESP_OK) return false;
    uint8_t n = (uint8_t)((p[0] - p[2]) & 0x1F);
    if (p[1]) {
        s_state.overflow += p[1];
        if (n == 0) n = 32;
    }
    while (n) {
        const uint8_t k = (n > 8) ? 8 : n;
        uint8_t d[8 * 6] = {0};
        if (read_regs(REG_FIFO_DATA, d, k * 6u) != ESP_OK) return false;
        bool todo_cero = true;
        for (uint8_t i = 0; i < k * 6 && todo_cero; i++) todo_cero = (d[i] == 0);
        if (todo_cero) return false;
        for (uint8_t i = 0; i < k; i++) {
            const uint8_t *s = &d[i * 6];
            const uint32_t red = (((uint32_t)s[0] << 16) | ((uint32_t)s[1] << 8) | s[2]) & 0x3FFFF;
            const uint32_t ir = (((uint32_t)s[3] << 16) | ((uint32_t)s[4] << 8) | s[5]) & 0x3FFFF;
            process_sample(red, ir);
        }
        n = (uint8_t)(n - k);
    }
    return true;
}

const axt_max_state_t *axt_max_state(void) { return &s_state; }
