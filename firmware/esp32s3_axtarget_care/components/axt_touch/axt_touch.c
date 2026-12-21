/*
 * Driver mínimo del SPD2010. No reproduce la máquina de estados completa del
 * ejemplo (que incluye comandos de arranque del CPU del táctil); implementa
 * el camino de lectura de paquetes HDP y el arranque si el controlador está
 * en BIOS/CPU, que es lo que necesita LVGL a 20 Hz.
 */
#include "axt_touch.h"

#include <string.h>
#include "axt_board.h"
#include "esp_log.h"
#include "esp_rom_sys.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#define REG_STATUS      0x2000
#define REG_HDP         0x0003
#define REG_HDP_STATUS  0xFC02
#define CMD_POINT_MODE  0x5000
#define CMD_START       0x4600
#define CMD_CPU_START   0x0400
#define CMD_CLEAR_INT   0x0200

static const char *TAG = "axt_touch";
static bool s_ready;

static esp_err_t touch_read16(uint16_t reg, uint8_t *data, size_t len)
{
    if (!axt_i2c_lock(15)) return ESP_ERR_TIMEOUT;
    esp_err_t err = axt_i2c_read_reg16(AXT_SPD2010_ADDR, reg, data, len);
    axt_i2c_unlock();
    return err;
}

static esp_err_t touch_cmd(uint16_t cmd, uint16_t value)
{
    uint8_t payload[2] = {(uint8_t)(value & 0xFF), (uint8_t)(value >> 8)};
    if (!axt_i2c_lock(15)) return ESP_ERR_TIMEOUT;
    esp_err_t err = axt_i2c_write_reg16(AXT_SPD2010_ADDR, cmd, payload, sizeof(payload));
    axt_i2c_unlock();
    esp_rom_delay_us(200);
    return err;
}

esp_err_t axt_touch_init(void)
{
    /* Reset del táctil por el expansor (EXIO1). */
    axt_exio_set(AXT_TOUCH_RST_EXIO, false);
    vTaskDelay(pdMS_TO_TICKS(50));
    axt_exio_set(AXT_TOUCH_RST_EXIO, true);
    vTaskDelay(pdMS_TO_TICKS(50));

    uint8_t status[4] = {0};
    esp_err_t err = touch_read16(REG_STATUS, status, sizeof(status));
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "SPD2010 no responde en 0x%02X: %s", AXT_SPD2010_ADDR, esp_err_to_name(err));
        s_ready = false;
        return err;
    }
    s_ready = true;
    ESP_LOGI(TAG, "Táctil listo (estado 0x%02X 0x%02X)", status[0], status[1]);
    return ESP_OK;
}

uint8_t axt_touch_read(axt_touch_point_t *points, uint8_t max_points)
{
    if (!s_ready || points == NULL || max_points == 0) return 0;

    uint8_t status[4] = {0};
    if (touch_read16(REG_STATUS, status, sizeof(status)) != ESP_OK) return 0;

    const bool pt_exist = (status[0] & 0x01) != 0;
    const bool in_bios = (status[1] & 0x40) != 0;
    const bool in_cpu = (status[1] & 0x20) != 0;
    const bool cpu_run = (status[1] & 0x08) != 0;
    const uint16_t read_len = (uint16_t)((status[3] << 8) | status[2]);

    if (in_bios) {
        touch_cmd(CMD_CLEAR_INT, 1);
        touch_cmd(CMD_CPU_START, 1);
        return 0;
    }
    if (in_cpu) {
        touch_cmd(CMD_POINT_MODE, 0);
        touch_cmd(CMD_START, 0);
        touch_cmd(CMD_CLEAR_INT, 1);
        return 0;
    }
    if (!pt_exist || read_len < 10 || read_len > 64) {
        if (cpu_run && read_len == 0) touch_cmd(CMD_CLEAR_INT, 1);
        return 0;
    }

    uint8_t data[64] = {0};
    if (touch_read16(REG_HDP, data, read_len) != ESP_OK) return 0;
    if (data[4] > 0x0A) {
        touch_cmd(CMD_CLEAR_INT, 1);
        return 0;
    }

    uint8_t count = (uint8_t)((read_len - 4) / 6);
    if (count > AXT_TOUCH_MAX_POINTS) count = AXT_TOUCH_MAX_POINTS;
    if (count > max_points) count = max_points;
    for (uint8_t i = 0; i < count; i++) {
        const uint8_t *p = &data[4 + i * 6];
        points[i].x = (uint16_t)(((p[3] & 0xF0) << 4) | p[1]);
        points[i].y = (uint16_t)(((p[3] & 0x0F) << 8) | p[2]);
        points[i].weight = p[4];
    }

    /* Drenar paquetes HDP restantes igual que el ejemplo oficial de Waveshare. */
    uint8_t hdp[8] = {0};
    for (int guard = 0; guard < 4; guard++) {
        if (touch_read16(REG_HDP_STATUS, hdp, sizeof(hdp)) != ESP_OK) break;
        const uint8_t status = hdp[5];
        const uint16_t remain = (uint16_t)(hdp[2] | ((uint16_t)hdp[3] << 8));
        if (status == 0x82) {
            touch_cmd(CMD_CLEAR_INT, 1);
            break;
        }
        if (status == 0x00 && remain > 0) {
            uint8_t drain[64];
            const uint16_t len = remain > sizeof(drain) ? sizeof(drain) : remain;
            if (touch_read16(REG_HDP, drain, len) != ESP_OK) break;
            continue;
        }
        break;
    }
    return count;
}
