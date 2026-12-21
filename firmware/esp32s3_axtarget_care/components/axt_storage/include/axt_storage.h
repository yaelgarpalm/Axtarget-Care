/*
 * Persistencia del dispositivo: ajustes en NVS y registro de eventos en
 * SPIFFS (partición "storage").
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    uint8_t brightness;        /* 0..100 */
    uint8_t volume;            /* 0..100 */
    bool voice_enabled;
    bool fall_enabled;
    uint8_t voice_threshold;   /* 0..100 (%) */
    int16_t tz_offset_min;     /* minutos respecto a UTC */
    uint32_t fall_count;       /* contador compatible con el servicio legacy */
    char wifi_ssid[33];
    char wifi_pass[65];
    char api_token[65];        /* token Bearer del HTTPS local */
} axt_settings_t;

esp_err_t axt_storage_init(void);
axt_settings_t *axt_settings(void);
esp_err_t axt_settings_save(void);
void axt_settings_reset_defaults(void);

/** Añade una línea al registro de eventos (CSV). */
esp_err_t axt_storage_append_event(const char *line);
/** Lee hasta max líneas del registro (las últimas). Devuelve cuántas. */
int axt_storage_load_events(char lines[][128], int max);
/** Reescribe el registro con las líneas indicadas. */
esp_err_t axt_storage_rewrite_events(char lines[][128], int count);

#ifdef __cplusplus
}
#endif
