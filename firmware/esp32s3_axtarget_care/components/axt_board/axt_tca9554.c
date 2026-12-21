/*
 * Expansor TCA9554PWR (0x20). Controla el reset de pantalla (P2), el reset
 * del táctil (P1), el CS de la tarjeta TF (P3) y las interrupciones del
 * QMI8658 (P4/P5). Registros: 0x00 entrada, 0x01 salida, 0x03 dirección.
 */
#include "axt_board.h"

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"

#define REG_INPUT    0x00
#define REG_OUTPUT   0x01
#define REG_POLARITY 0x02
#define REG_CONFIG   0x03

static const char *TAG = "axt_exio";
static uint8_t s_output = 0xFF;   /* todas las líneas altas: periféricos fuera de reset */
static uint8_t s_config = 0x00;   /* 0 = salida */

static esp_err_t write_reg(uint8_t reg, uint8_t value)
{
    if (!axt_i2c_lock(100)) return ESP_ERR_TIMEOUT;
    esp_err_t err = axt_i2c_write_reg8(AXT_TCA9554_ADDR, reg, value);
    axt_i2c_unlock();
    return err;
}

static esp_err_t read_reg(uint8_t reg, uint8_t *value)
{
    if (!axt_i2c_lock(100)) return ESP_ERR_TIMEOUT;
    esp_err_t err = axt_i2c_read_reg8(AXT_TCA9554_ADDR, reg, value, 1);
    axt_i2c_unlock();
    return err;
}

esp_err_t axt_exio_init(void)
{
    esp_err_t err = write_reg(REG_CONFIG, s_config);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "TCA9554 no responde en 0x%02X: %s", AXT_TCA9554_ADDR, esp_err_to_name(err));
        return err;
    }
    err = write_reg(REG_OUTPUT, s_output);
    if (err != ESP_OK) return err;
    /* Pulso de reset de pantalla y táctil. */
    axt_exio_set(AXT_EXIO_LCD_RST, false);
    axt_exio_set(AXT_EXIO_TOUCH_RST, false);
    vTaskDelay(pdMS_TO_TICKS(50));
    axt_exio_set(AXT_EXIO_LCD_RST, true);
    axt_exio_set(AXT_EXIO_TOUCH_RST, true);
    vTaskDelay(pdMS_TO_TICKS(50));
    ESP_LOGI(TAG, "Expansor listo (salida 0x%02X)", s_output);
    return ESP_OK;
}

esp_err_t axt_exio_set(uint8_t pin, bool level)
{
    if (pin < 1 || pin > 8) return ESP_ERR_INVALID_ARG;
    uint8_t bit = (uint8_t)(1u << (pin - 1));
    uint8_t next = level ? (s_output | bit) : (s_output & (uint8_t)~bit);
    if (next == s_output) return ESP_OK;
    esp_err_t err = write_reg(REG_OUTPUT, next);
    if (err == ESP_OK) s_output = next;
    return err;
}

esp_err_t axt_exio_mode_input(uint8_t pin, bool input)
{
    if (pin < 1 || pin > 8) return ESP_ERR_INVALID_ARG;
    uint8_t bit = (uint8_t)(1u << (pin - 1));
    uint8_t next = input ? (s_config | bit) : (s_config & (uint8_t)~bit);
    if (next == s_config) return ESP_OK;
    esp_err_t err = write_reg(REG_CONFIG, next);
    if (err == ESP_OK) s_config = next;
    return err;
}

esp_err_t axt_exio_read(uint8_t pin, bool *level)
{
    if (pin < 1 || pin > 8 || level == NULL) return ESP_ERR_INVALID_ARG;
    uint8_t value = 0;
    esp_err_t err = read_reg(REG_INPUT, &value);
    if (err == ESP_OK) *level = (value & (1u << (pin - 1))) != 0;
    return err;
}
