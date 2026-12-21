/*
 * Extractor MFCC portátil (sin dependencias de ESP-IDF) para el detector de
 * palabras clave. Debe coincidir exactamente con tools/voice_model/train_voice_model.py:
 *
 *   frecuencia 16 kHz · trama 512 (32 ms) · salto 320 (20 ms) · ventana Hann
 *   ventana de decisión 16384 muestras (1,024 s) = 50 tramas
 *   26 filtros mel entre 20 y 7600 Hz · log natural · DCT-II 13 coeficientes
 *   agrupación 10 bloques x 5 tramas (media) = 130 características
 *   normalización por media cepstral (CMN) de cada coeficiente
 */
#pragma once

#include <stdint.h>

#define AXT_MFCC_COEFFS 13
#define AXT_MFCC_FRAME 512
#define AXT_MFCC_HOP 320
#define AXT_MFCC_WINDOW 16384
#define AXT_MFCC_FRAMES 50
#define AXT_MFCC_BLOCKS 10
#define AXT_MFCC_FEATURES 130
#define AXT_MFCC_SAMPLE_RATE 16000

/** Calcula los 13 coeficientes de una trama de 512 muestras. */
void axt_mfcc_frame(const int16_t *pcm, float out[AXT_MFCC_COEFFS]);

/** Extrae las 130 características de una ventana de 16384 muestras. */
void axt_mfcc_features(const int16_t *pcm, float out[AXT_MFCC_FEATURES]);
