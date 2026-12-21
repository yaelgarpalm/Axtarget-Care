/*
 * Driver del QMI8658.
 *
 * Configuración:
 *   CTRL1 = 0x40  auto-incremento de dirección, oscilador encendido
 *   CTRL2 = 0x27  ODR 60 Hz, ±8 g
 *   CTRL3 = 0x57  ODR 60 Hz, ±512 dps
 *   CTRL5 = 0x0D / 0xC0  filtro paso bajo en acelerómetro y giroscopio
 *   CTRL7 = 0x43  acelerómetro y giroscopio en modo normal
 *
 * El bucle de sensores lee a 50 Hz, de modo que la ODR de 60 Hz garantiza
 * una muestra nueva en cada lectura.
 */
#include "axt_qmi8658.h"

#include <math.h>
#include "axt_board.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#define REG_WHO_AM_I 0x00
#define REG_CTRL1    0x02
#define REG_CTRL2    0x03
#define REG_CTRL3    0x04
#define REG_CTRL5    0x06
#define REG_CTRL6    0x07
#define REG_CTRL7    0x08
#define REG_AX_L     0x35
#define REG_GX_L     0x3B

#define WHO_AM_I_QMI8658 0x05
#define ACC_LSB_PER_G    4096.0f       /* ±8 g en 16 bits */
#define GYRO_DPS_PER_LSB (512.0f / 32768.0f)

static const char *TAG = "axt_qmi";
static bool s_present;
static float s_gyro_bias[3];

static esp_err_t write_reg(uint8_t reg, uint8_t value)
{
    if (!axt_i2c_lock(100)) return ESP_ERR_TIMEOUT;
    esp_err_t err = axt_i2c_write_reg8(AXT_QMI8658_ADDR, reg, value);
    axt_i2c_unlock();
    return err;
}

static esp_err_t read_regs(uint8_t reg, uint8_t *data, size_t len)
{
    if (!axt_i2c_lock(100)) return ESP_ERR_TIMEOUT;
    esp_err_t err = axt_i2c_read_reg8(AXT_QMI8658_ADDR, reg, data, len);
    axt_i2c_unlock();
    return err;
}

esp_err_t axt_qmi_init(void)
{
    uint8_t id = 0;
    esp_err_t err = read_regs(REG_WHO_AM_I, &id, 1);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "QMI8658 no responde en 0x%02X: %s", AXT_QMI8658_ADDR, esp_err_to_name(err));
        s_present = false;
        return err;
    }
    if (id != WHO_AM_I_QMI8658) {
        ESP_LOGW(TAG, "WHO_AM_I=0x%02X (se esperaba 0x05)", id);
        s_present = false;
        return ESP_ERR_INVALID_VERSION;
    }

    err = write_reg(REG_CTRL1, 0x40);
    if (err == ESP_OK) err = write_reg(REG_CTRL2, 0x27);
    if (err == ESP_OK) err = write_reg(REG_CTRL3, 0x57);
    if (err == ESP_OK) err = write_reg(REG_CTRL5, 0x0D);
    if (err == ESP_OK) err = write_reg(REG_CTRL6, 0x00);
    if (err == ESP_OK) err = write_reg(REG_CTRL7, 0x43);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Configuración fallida: %s", esp_err_to_name(err));
        s_present = false;
        return err;
    }
    vTaskDelay(pdMS_TO_TICKS(60));

    uint8_t check[3] = {0};
    if (read_regs(REG_CTRL2, check, sizeof(check)) == ESP_OK) {
        if (check[0] != 0x27 || check[1] != 0x57) {
            ESP_LOGW(TAG, "Configuración no confirmada (CTRL2=0x%02X CTRL3=0x%02X)", check[0], check[1]);
        }
    }
    s_present = true;
    ESP_LOGI(TAG, "QMI8658 listo (±8 g, ±512 dps, ODR 60 Hz)");
    return ESP_OK;
}

bool axt_qmi_present(void) { return s_present; }

esp_err_t axt_qmi_read(axt_imu_sample_t *sample)
{
    if (sample == NULL) return ESP_ERR_INVALID_ARG;
    uint8_t raw[12] = {0};
    if (read_regs(REG_AX_L, raw, sizeof(raw)) != ESP_OK) {
        s_present = false;
        return ESP_FAIL;
    }

    int16_t a[3], g[3];
    for (int i = 0; i < 3; i++) {
        a[i] = (int16_t)((raw[i * 2 + 1] << 8) | raw[i * 2]);
        g[i] = (int16_t)((raw[6 + i * 2 + 1] << 8) | raw[6 + i * 2]);
    }

    sample->raw_acc[0] = a[0];
    sample->raw_acc[1] = a[1];
    sample->raw_acc[2] = a[2];
    sample->raw_gyr[0] = g[0];
    sample->raw_gyr[1] = g[1];
    sample->raw_gyr[2] = g[2];

    sample->ax_mg = (int32_t)lroundf((float)a[0] * 1000.0f / ACC_LSB_PER_G);
    sample->ay_mg = (int32_t)lroundf((float)a[1] * 1000.0f / ACC_LSB_PER_G);
    sample->az_mg = (int32_t)lroundf((float)a[2] * 1000.0f / ACC_LSB_PER_G);
    sample->mag_mg = (int32_t)lroundf(sqrtf((float)sample->ax_mg * sample->ax_mg +
                                            (float)sample->ay_mg * sample->ay_mg +
                                            (float)sample->az_mg * sample->az_mg));

    sample->gx_dps = (float)g[0] * GYRO_DPS_PER_LSB - s_gyro_bias[0];
    sample->gy_dps = (float)g[1] * GYRO_DPS_PER_LSB - s_gyro_bias[1];
    sample->gz_dps = (float)g[2] * GYRO_DPS_PER_LSB - s_gyro_bias[2];
    return ESP_OK;
}

esp_err_t axt_qmi_calibrate(uint16_t samples)
{
    if (samples == 0) samples = 200;
    double sum[3] = {0, 0, 0};
    axt_imu_sample_t s;
    uint16_t valid = 0;
    for (uint16_t i = 0; i < samples; i++) {
        if (axt_qmi_read(&s) == ESP_OK) {
            sum[0] += s.gx_dps + s_gyro_bias[0];
            sum[1] += s.gy_dps + s_gyro_bias[1];
            sum[2] += s.gz_dps + s_gyro_bias[2];
            valid++;
        }
        vTaskDelay(pdMS_TO_TICKS(20));
    }
    if (valid < samples / 2) return ESP_FAIL;
    for (int i = 0; i < 3; i++) s_gyro_bias[i] = (float)(sum[i] / valid);
    ESP_LOGI(TAG, "Sesgo del giroscopio: %.2f / %.2f / %.2f dps", s_gyro_bias[0], s_gyro_bias[1],
             s_gyro_bias[2]);
    return ESP_OK;
}
