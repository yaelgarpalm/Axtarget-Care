/*
 * Detector de solicitudes de ayuda por voz, sin Internet.
 *
 * Flujo: micrófono I2S → Alkove Spot español en ESP32-S3 → compuerta de
 * confirmación y nivel (axt_voice_gate) → evento BLE/UI. Spot detecta «ayuda»,
 * «necesito ayuda», «auxilio», «me siento mal» y «necesito asistencia» sin
 * conexión.
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    AXT_VOICE_NONE = 0,
    AXT_VOICE_NOISE = 1,
    AXT_VOICE_SPEECH = 2,
    AXT_VOICE_HELP = 3,
    AXT_VOICE_UNKNOWN = 4,
} axt_voice_class_t;

typedef struct {
    uint8_t cls;             /* axt_voice_class_t */
    uint16_t confidence;     /* 0..1000 */
    uint16_t rms;
    bool model_loaded;
    bool demo_model;
    uint32_t windows;
    uint32_t help_events;
} axt_voice_status_t;

typedef void (*axt_voice_cb_t)(axt_voice_class_t cls, uint16_t confidence);

esp_err_t axt_voice_init(axt_voice_cb_t callback);
esp_err_t axt_voice_start(void);
void axt_voice_set_enabled(bool enabled);
bool axt_voice_enabled(void);
void axt_voice_set_threshold(uint8_t percent);
uint8_t axt_voice_threshold(void);
void axt_voice_get_status(axt_voice_status_t *out);
const char *axt_voice_class_name(uint8_t cls);
/** Comprueba el estado del modelo mapeado desde la partición voice_model. */
esp_err_t axt_voice_reload_model(void);

#ifdef __cplusplus
}
#endif
