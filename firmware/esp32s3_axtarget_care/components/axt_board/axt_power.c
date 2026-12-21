/*
 * Energía y retroiluminación.
 *
 * - GPIO6: botón PWR (activo en bajo), leído por la tarea de aplicación.
 * - GPIO7: retención de alimentación. Debe quedar en alto para que la placa
 *   siga encendida al soltar el botón cuando funciona con batería.
 * - GPIO5: retroiluminación por PWM (LEDC, 13 bits, 5 kHz), como en el
 *   ejemplo oficial.
 */
#include "axt_board.h"

#include "driver/gpio.h"
#include "driver/ledc.h"
#include "esp_log.h"

#define LEDC_TIMER      LEDC_TIMER_0
#define LEDC_MODE       LEDC_LOW_SPEED_MODE
#define LEDC_CHANNEL    LEDC_CHANNEL_0
#define LEDC_RES        LEDC_TIMER_13_BIT
#define LEDC_MAX_DUTY   ((1 << LEDC_RES) - 1)
#define LEDC_FREQ_HZ    5000

static const char *TAG = "axt_power";
static uint8_t s_backlight = 70;

esp_err_t axt_backlight_init(void)
{
    gpio_config_t io = {
        .pin_bit_mask = 1ULL << AXT_LCD_BL_GPIO,
        .mode = GPIO_MODE_OUTPUT,
    };
    esp_err_t err = gpio_config(&io);
    if (err != ESP_OK) return err;

    ledc_timer_config_t timer = {
        .duty_resolution = LEDC_RES,
        .freq_hz = LEDC_FREQ_HZ,
        .speed_mode = LEDC_MODE,
        .timer_num = LEDC_TIMER,
        .clk_cfg = LEDC_AUTO_CLK,
    };
    err = ledc_timer_config(&timer);
    if (err != ESP_OK) return err;

    ledc_channel_config_t channel = {
        .gpio_num = AXT_LCD_BL_GPIO,
        .speed_mode = LEDC_MODE,
        .channel = LEDC_CHANNEL,
        .timer_sel = LEDC_TIMER,
        .duty = 0,
        .hpoint = 0,
    };
    err = ledc_channel_config(&channel);
    if (err != ESP_OK) return err;

    axt_backlight_set(s_backlight);
    return ESP_OK;
}

esp_err_t axt_backlight_set(uint8_t percent)
{
    if (percent > 100) percent = 100;
    s_backlight = percent;
    /* Misma curva que el ejemplo oficial: 81 cuentas por punto porcentual. */
    uint32_t duty = (percent == 0) ? 0 : (uint32_t)(LEDC_MAX_DUTY - (81u * (100u - percent)));
    esp_err_t err = ledc_set_duty(LEDC_MODE, LEDC_CHANNEL, duty);
    if (err == ESP_OK) err = ledc_update_duty(LEDC_MODE, LEDC_CHANNEL);
    return err;
}

uint8_t axt_backlight_get(void) { return s_backlight; }

esp_err_t axt_power_init(void)
{
    gpio_config_t key = {
        .pin_bit_mask = 1ULL << AXT_PWR_KEY_GPIO,
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
    };
    esp_err_t err = gpio_config(&key);
    if (err != ESP_OK) return err;

    gpio_config_t hold = {
        .pin_bit_mask = 1ULL << AXT_PWR_HOLD_GPIO,
        .mode = GPIO_MODE_OUTPUT,
    };
    err = gpio_config(&hold);
    if (err != ESP_OK) return err;

    /* Retención activa: la placa queda encendida tras soltar el botón. */
    gpio_set_level(AXT_PWR_HOLD_GPIO, 1);
    ESP_LOGI(TAG, "Energía retenida (GPIO%d), botón en GPIO%d", AXT_PWR_HOLD_GPIO, AXT_PWR_KEY_GPIO);
    return ESP_OK;
}

bool axt_power_key_pressed(void)
{
    return gpio_get_level(AXT_PWR_KEY_GPIO) == 0;
}

void axt_power_hold(bool on)
{
    gpio_set_level(AXT_PWR_HOLD_GPIO, on ? 1 : 0);
}
