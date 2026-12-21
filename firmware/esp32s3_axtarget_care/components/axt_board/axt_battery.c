/*
 * Batería de litio 3.7 V. La placa lleva un divisor ×3 en GPIO8 (ADC1 canal
 * 7) y el ejemplo oficial aplica el factor de calibración 0.990476.
 *
 * El porcentaje es una aproximación lineal por tramos de la curva de descarga
 * típica de una celda Li-ion; no sustituye a un medidor de carga.
 */
#include "axt_board.h"

#include "esp_adc/adc_oneshot.h"
#include "esp_adc/adc_cali.h"
#include "esp_adc/adc_cali_scheme.h"
#include "esp_log.h"

static const char *TAG = "axt_bat";
static adc_oneshot_unit_handle_t s_adc;
static adc_cali_handle_t s_cali;
static bool s_calibrated;
static bool s_ready;

esp_err_t axt_battery_init(void)
{
    if (s_ready) return ESP_OK;

    adc_oneshot_unit_init_cfg_t unit = {.unit_id = ADC_UNIT_1};
    esp_err_t err = adc_oneshot_new_unit(&unit, &s_adc);
    if (err != ESP_OK) return err;

    adc_oneshot_chan_cfg_t chan = {
        .atten = ADC_ATTEN_DB_12,
        .bitwidth = ADC_BITWIDTH_DEFAULT,
    };
    err = adc_oneshot_config_channel(s_adc, AXT_BAT_ADC_CHANNEL, &chan);
    if (err != ESP_OK) {
        adc_oneshot_del_unit(s_adc);
        s_adc = NULL;
        return err;
    }

    adc_cali_curve_fitting_config_t cali = {
        .unit_id = ADC_UNIT_1,
        .chan = AXT_BAT_ADC_CHANNEL,
        .atten = ADC_ATTEN_DB_12,
        .bitwidth = ADC_BITWIDTH_DEFAULT,
    };
    s_calibrated = (adc_cali_create_scheme_curve_fitting(&cali, &s_cali) == ESP_OK);
    s_ready = true;
    ESP_LOGI(TAG, "ADC listo (calibración %s)", s_calibrated ? "por eFuse" : "sin calibrar");
    return ESP_OK;
}

float axt_battery_voltage(void)
{
    if (!s_ready || s_adc == NULL) return 0.0f;
    int raw = 0;
    if (adc_oneshot_read(s_adc, AXT_BAT_ADC_CHANNEL, &raw) != ESP_OK) return 0.0f;
    int mv = 0;
    if (s_calibrated) {
        if (adc_cali_raw_to_voltage(s_cali, raw, &mv) != ESP_OK) return 0.0f;
    } else {
        /* 12 dB: 0..~3.1 V en 4095 cuentas. */
        mv = raw * 3100 / 4095;
    }
    return ((float)mv * AXT_BAT_DIVIDER / 1000.0f) / AXT_BAT_CAL_OFFSET;
}

uint8_t axt_battery_percent(void)
{
    const float v = axt_battery_voltage();
    if (v <= 3.30f) return 0;
    if (v >= 4.15f) return 100;
    /* Tabla de descarga aproximada: tensión → porcentaje. */
    static const float volt[] = {3.30f, 3.55f, 3.70f, 3.80f, 3.90f, 4.00f, 4.15f};
    static const float pct[]  = {0.0f,  15.0f, 40.0f, 60.0f, 75.0f, 88.0f, 100.0f};
    for (size_t i = 1; i < sizeof(volt) / sizeof(volt[0]); i++) {
        if (v <= volt[i]) {
            const float t = (v - volt[i - 1]) / (volt[i] - volt[i - 1]);
            return (uint8_t)(pct[i - 1] + t * (pct[i] - pct[i - 1]) + 0.5f);
        }
    }
    return 100;
}
