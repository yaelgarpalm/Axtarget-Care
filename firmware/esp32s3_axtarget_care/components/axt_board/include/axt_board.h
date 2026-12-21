/*
 * AxTarget Care · capa de placa para Waveshare ESP32-S3-Touch-LCD-1.46.
 *
 * Todos los pines y direcciones provienen de la documentación oficial
 * (docs.waveshare.com/ESP32-S3-Touch-LCD-1.46, "Internal Hardware
 * Connections") y del ejemplo ESP-IDF oficial del fabricante. No son
 * valores supuestos.
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"
#include "driver/i2c.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ---- Bus I²C integrado (táctil, RTC, IMU, expansor y MAX30102) ---- */
#define AXT_I2C_PORT        0
#define AXT_I2C_SCL_GPIO    10
#define AXT_I2C_SDA_GPIO    11
#define AXT_I2C_FREQ_HZ     400000

/* ---- Direcciones verificadas ---- */
#define AXT_TCA9554_ADDR    0x20
#define AXT_PCF85063_ADDR   0x51
#define AXT_SPD2010_ADDR    0x53
#define AXT_QMI8658_ADDR    0x6B   /* SA0 = alto en esta placa */
#define AXT_MAX30102_ADDR   0x57   /* sensor externo en el header I²C */

/* ---- Pantalla (QSPI) ---- */
#define AXT_LCD_H_RES       412
#define AXT_LCD_V_RES       412
#define AXT_LCD_SCK_GPIO    40
#define AXT_LCD_D0_GPIO     46
#define AXT_LCD_D1_GPIO     45
#define AXT_LCD_D2_GPIO     42
#define AXT_LCD_D3_GPIO     41
#define AXT_LCD_CS_GPIO     21
#define AXT_LCD_TE_GPIO     18
#define AXT_LCD_BL_GPIO     5
#define AXT_LCD_RST_EXIO    2
#define AXT_TOUCH_RST_EXIO  1
#define AXT_TOUCH_INT_GPIO  4
#define AXT_IMU_INT1_EXIO   5
#define AXT_IMU_INT2_EXIO   4
#define AXT_RTC_INT_GPIO    9

/* ---- Audio ---- */
#define AXT_MIC_WS_GPIO     2
#define AXT_MIC_SCK_GPIO    15
#define AXT_MIC_SD_GPIO     39
#define AXT_SPK_DOUT_GPIO   47
#define AXT_SPK_LRCK_GPIO   38
#define AXT_SPK_BCLK_GPIO   48

/* ---- Energía ---- */
#define AXT_BAT_ADC_CHANNEL ADC_CHANNEL_7   /* GPIO8, divisor ×3 */
#define AXT_BAT_DIVIDER     3.0f
#define AXT_BAT_CAL_OFFSET  0.990476f
#define AXT_PWR_KEY_GPIO    6
#define AXT_PWR_HOLD_GPIO   7

/* ---- Expansor TCA9554 ---- */
#define AXT_EXIO_LCD_RST    2
#define AXT_EXIO_TOUCH_RST  1
#define AXT_EXIO_SD_CS      3

/** Inicializa I²C, expansor, batería, RTC y energía. */
esp_err_t axt_board_init(void);

/* ---- I²C con exclusión mutua ---- */
bool axt_i2c_lock(uint32_t timeout_ms);
void axt_i2c_unlock(void);
esp_err_t axt_i2c_write(uint8_t addr, const uint8_t *data, size_t len);
esp_err_t axt_i2c_read(uint8_t addr, uint8_t *data, size_t len);
esp_err_t axt_i2c_write_read(uint8_t addr, const uint8_t *wr, size_t wr_len,
                             uint8_t *rd, size_t rd_len);
esp_err_t axt_i2c_write_reg8(uint8_t addr, uint8_t reg, uint8_t value);
esp_err_t axt_i2c_read_reg8(uint8_t addr, uint8_t reg, uint8_t *value, size_t len);
esp_err_t axt_i2c_write_reg16(uint8_t addr, uint16_t reg, const uint8_t *data, size_t len);
esp_err_t axt_i2c_read_reg16(uint8_t addr, uint16_t reg, uint8_t *data, size_t len);

/* ---- Expansor ---- */
esp_err_t axt_exio_init(void);
esp_err_t axt_exio_set(uint8_t pin, bool level);
esp_err_t axt_exio_mode_input(uint8_t pin, bool input);
esp_err_t axt_exio_read(uint8_t pin, bool *level);

/** Inicializa solo el bus I²C (usado por las pruebas de componentes). */
esp_err_t axt_board_i2c_init(void);

/* ---- Pantalla ---- */
esp_err_t axt_backlight_init(void);
esp_err_t axt_backlight_set(uint8_t percent);   /* 0..100 */
uint8_t axt_backlight_get(void);

/* ---- Batería ---- */
esp_err_t axt_battery_init(void);
float axt_battery_voltage(void);
uint8_t axt_battery_percent(void);

/* ---- Reloj ---- */
esp_err_t axt_rtc_init(void);
esp_err_t axt_rtc_read(int64_t *epoch_seconds);
esp_err_t axt_rtc_write(int64_t epoch_seconds);
/** Ajusta el reloj del sistema y el RTC. */
esp_err_t axt_time_set(int64_t epoch_seconds);
/** Segundos desde 1970 según el reloj del sistema. */
int64_t axt_time_now(void);

/* ---- Energía ---- */
esp_err_t axt_power_init(void);
bool axt_power_key_pressed(void);
void axt_power_hold(bool on);

#ifdef __cplusplus
}
#endif
