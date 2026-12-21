/*
 * Audio de la placa ESP32-S3-Touch-LCD-1.46.
 *
 * - Micrófono: I2S1, 16 kHz, ranuras de 32 bits, canal derecho (WS=2, SCK=15,
 *   SD=39). Se entrega como PCM 16 bits ya escalado.
 * - Altavoz: PCM5101 por I2S0 (BCK=48, LRCK=38, DIN=47), 16 bits.
 *
 * Los tonos se generan en una tarea propia con una cola, de modo que ninguna
 * tarea crítica (detección de caídas, sensores) se bloquee esperando al
 * amplificador.
 */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

#define AXT_AUDIO_RATE 16000

typedef struct {
    uint16_t freq_hz;
    uint16_t on_ms;
    uint16_t off_ms;
    uint16_t repeats;   /* 0xFFFF = hasta que se llame a axt_audio_stop() */
    uint8_t gain;       /* 0 = volumen configurado, 1..100 = ganancia fija */
} axt_tone_t;

esp_err_t axt_audio_init(void);

/** Lee muestras del micrófono. Devuelve el número de muestras leídas. */
size_t axt_audio_read(int16_t *dst, size_t frames, uint32_t timeout_ms);

/** Encola un tono (no bloquea). */
esp_err_t axt_audio_play(const axt_tone_t *tone);
/** Detiene el tono en curso y vacía la cola. */
void axt_audio_stop(void);
void axt_audio_set_volume(uint8_t percent);

/** Tono corto de confirmación. */
void axt_audio_confirm(void);
/** Patrón de alerta (se repite hasta axt_audio_stop). */
void axt_audio_alert(void);

#ifdef __cplusplus
}
#endif
