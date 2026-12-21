/*
 * Compuerta de decisión para la detección de solicitudes de ayuda por voz.
 *
 * El motor Alkove Spot entrega candidatos (palabra, score, umbral del
 * variante). Esta compuerta decide si un candidato dispara la alerta:
 *
 *   1. score >= umbral efectivo (umbral del variante + ajuste de sensibilidad);
 *   2. nivel de audio: el pico de RMS de la ventana debe superar un mínimo
 *      absoluto y un margen sobre el ruido de fondo reciente;
 *   3. intervalo refractario de 8 s entre alertas aceptadas;
 *   4. un score claro dispara de inmediato; un score borderline necesita una
 *      segunda detección en 3,5 s (reduce falsos positivos por un pico aislado).
 *
 * C puro, sin dependencias de ESP-IDF, para poder probarlo en el PC.
 * Los umbrales son heurísticos y están documentados en 06-modelo-voz.md.
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define AXT_VOICE_GATE_DEFAULT_THRESHOLD 70U
#define AXT_VOICE_GATE_MIN_RMS 180U
#define AXT_VOICE_GATE_SNR_NUM 3U          /* pico >= fondo * 3/2 (1,5x) */
#define AXT_VOICE_GATE_SNR_DEN 2U
#define AXT_VOICE_GATE_CONFIRM_MARGIN 0.20f
#define AXT_VOICE_GATE_CONFIRM_MS 3500U
#define AXT_VOICE_GATE_COOLDOWN_MS 8000U

typedef enum {
    AXT_VOICE_GATE_NONE = 0,       /* score por debajo del umbral efectivo */
    AXT_VOICE_GATE_WAIT_CONFIRM,   /* borderline: espera una segunda detección */
    AXT_VOICE_GATE_ACCEPT,         /* disparar la alerta */
    AXT_VOICE_GATE_REJECT_LEVEL,   /* voz demasiado baja para el ruido de fondo */
    AXT_VOICE_GATE_REJECT_COOLDOWN /* ya hubo una alerta hace menos de 8 s */
} axt_voice_gate_result_t;

typedef struct {
    uint8_t threshold_percent; /* 50..95 */
    bool pending;
    uint8_t pending_word;
    uint32_t pending_ms;
    bool has_accept;
    uint32_t last_accept_ms;
} axt_voice_gate_t;

void axt_voice_gate_init(axt_voice_gate_t *gate);
void axt_voice_gate_set_threshold(axt_voice_gate_t *gate, uint8_t percent);
uint8_t axt_voice_gate_get_threshold(const axt_voice_gate_t *gate);

/** Umbral efectivo: umbral del variante (anywhere o pause) + ajuste de la UI. */
float axt_voice_gate_threshold(const axt_voice_gate_t *gate, float variant_threshold);

/**
 * Evalúa un candidato del motor.
 * peak_rms: mayor RMS de los bloques de la ventana detectada.
 * background_rms: mediana del RMS de los bloques anteriores a la ventana
 *                 (0 si no hay historial suficiente).
 */
axt_voice_gate_result_t axt_voice_gate_evaluate(axt_voice_gate_t *gate, uint8_t word,
                                                float score, float variant_threshold,
                                                uint16_t peak_rms, uint16_t background_rms,
                                                uint32_t now_ms);

const char *axt_voice_gate_result_name(axt_voice_gate_result_t result);

#ifdef __cplusplus
}
#endif
