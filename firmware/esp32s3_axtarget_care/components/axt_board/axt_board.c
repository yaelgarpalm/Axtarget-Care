#include "axt_board.h"

#include "esp_log.h"

static const char *TAG = "axt_board";

esp_err_t axt_board_init(void)
{
    esp_err_t err = axt_board_i2c_init();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "No se pudo iniciar I2C: %s", esp_err_to_name(err));
        return err;
    }

    /* El expansor debe quedar listo antes de liberar los resets de pantalla y táctil. */
    bool exio_ok = (axt_exio_init() == ESP_OK);

    err = axt_battery_init();
    if (err != ESP_OK) ESP_LOGW(TAG, "Batería sin ADC: %s", esp_err_to_name(err));

    err = axt_power_init();
    if (err != ESP_OK) ESP_LOGW(TAG, "Energía: %s", esp_err_to_name(err));

    err = axt_backlight_init();
    if (err != ESP_OK) ESP_LOGW(TAG, "Retroiluminación: %s", esp_err_to_name(err));

    if (exio_ok) {
        /* El RTC comparte bus; si no hay pila, el reloj queda sin hora válida. */
        axt_rtc_init();
    }
    return ESP_OK;
}
