/*
 * Bus I²C único de la placa, compartido por el táctil SPD2010, el RTC
 * PCF85063, el QMI8658, el expansor TCA9554 y el MAX30102 externo.
 *
 * El ejemplo oficial inicializa este bus a 400 kHz sin mutex. Aquí se añade
 * exclusión mutua porque varios periféricos usan registros de distinto ancho
 * (8 y 16 bits) y una trama mezclada corrompería la lectura del táctil.
 */
#include "axt_board.h"

#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "esp_log.h"

static const char *TAG = "axt_i2c";
static SemaphoreHandle_t s_lock;

#define AXT_I2C_TIMEOUT_MS 50

esp_err_t axt_board_i2c_init(void)
{
    i2c_config_t conf = {
        .mode = I2C_MODE_MASTER,
        .sda_io_num = AXT_I2C_SDA_GPIO,
        .scl_io_num = AXT_I2C_SCL_GPIO,
        .sda_pullup_en = GPIO_PULLUP_ENABLE,
        .scl_pullup_en = GPIO_PULLUP_ENABLE,
        .master.clk_speed = AXT_I2C_FREQ_HZ,
    };
    esp_err_t err = i2c_param_config(AXT_I2C_PORT, &conf);
    if (err != ESP_OK) return err;
    err = i2c_driver_install(AXT_I2C_PORT, conf.mode, 0, 0, 0);
    if (err != ESP_OK) return err;

    if (s_lock == NULL) {
        s_lock = xSemaphoreCreateRecursiveMutex();
        if (s_lock == NULL) return ESP_ERR_NO_MEM;
    }
    ESP_LOGI(TAG, "I2C listo (SCL=%d, SDA=%d, %d Hz)", AXT_I2C_SCL_GPIO, AXT_I2C_SDA_GPIO,
             AXT_I2C_FREQ_HZ);
    return ESP_OK;
}

bool axt_i2c_lock(uint32_t timeout_ms)
{
    if (s_lock == NULL) return false;
    return xSemaphoreTakeRecursive(s_lock, pdMS_TO_TICKS(timeout_ms)) == pdTRUE;
}

void axt_i2c_unlock(void)
{
    if (s_lock != NULL) xSemaphoreGiveRecursive(s_lock);
}

esp_err_t axt_i2c_write(uint8_t addr, const uint8_t *data, size_t len)
{
    return i2c_master_write_to_device(AXT_I2C_PORT, addr, data, len,
                                      pdMS_TO_TICKS(AXT_I2C_TIMEOUT_MS));
}

esp_err_t axt_i2c_read(uint8_t addr, uint8_t *data, size_t len)
{
    return i2c_master_read_from_device(AXT_I2C_PORT, addr, data, len,
                                       pdMS_TO_TICKS(AXT_I2C_TIMEOUT_MS));
}

esp_err_t axt_i2c_write_read(uint8_t addr, const uint8_t *wr, size_t wr_len,
                             uint8_t *rd, size_t rd_len)
{
    return i2c_master_write_read_device(AXT_I2C_PORT, addr, wr, wr_len, rd, rd_len,
                                        pdMS_TO_TICKS(AXT_I2C_TIMEOUT_MS));
}

esp_err_t axt_i2c_write_reg8(uint8_t addr, uint8_t reg, uint8_t value)
{
    uint8_t buf[2] = {reg, value};
    return axt_i2c_write(addr, buf, sizeof(buf));
}

esp_err_t axt_i2c_read_reg8(uint8_t addr, uint8_t reg, uint8_t *value, size_t len)
{
    return axt_i2c_write_read(addr, &reg, 1, value, len);
}

esp_err_t axt_i2c_write_reg16(uint8_t addr, uint16_t reg, const uint8_t *data, size_t len)
{
    uint8_t buf[2 + len];
    if (len > sizeof(buf) - 2) return ESP_ERR_INVALID_SIZE;
    buf[0] = (uint8_t)(reg >> 8);
    buf[1] = (uint8_t)(reg & 0xFF);
    memcpy(&buf[2], data, len);
    return axt_i2c_write(addr, buf, len + 2);
}

esp_err_t axt_i2c_read_reg16(uint8_t addr, uint16_t reg, uint8_t *data, size_t len)
{
    uint8_t buf[2] = {(uint8_t)(reg >> 8), (uint8_t)(reg & 0xFF)};
    return axt_i2c_write_read(addr, buf, 2, data, len);
}
