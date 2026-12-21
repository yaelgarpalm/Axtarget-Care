/*
 * MAX30102 (0x57): frecuencia cardíaca y estimación de SpO₂.
 *
 * El procesamiento de señal es el mismo que ya funcionaba en el UNO Q
 * (promedio ×4, 400 sps → 100 Hz, detección de picos con envolvente, mediana
 * de intervalos y SpO₂ por razón de razones con validación por ventanas).
 *
 * Las mediciones son experimentales y no constituyen un instrumento médico
 * certificado.
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Códigos de error, idénticos a los del sketch del UNO Q. */
typedef enum {
    AXT_MAX_OK = 0,
    AXT_MAX_ERR_SCL_BAJO = 1,
    AXT_MAX_ERR_SCL_FORZADO = 2,
    AXT_MAX_ERR_SDA_BAJO = 3,
    AXT_MAX_ERR_SIN_ACK = 4,
    AXT_MAX_ERR_ID = 5,
    AXT_MAX_ERR_LECTURA = 6,
    AXT_MAX_ERR_SIN_MUESTRAS = 7,
} axt_max_err_t;

typedef struct {
    int32_t bpm;
    int32_t spo2;          /* 0 = sin dato válido */
    bool finger;
    uint32_t ir;
    uint32_t red;
    bool saturated;
    bool ok;               /* sensor inicializado y respondiendo */
    axt_max_err_t err;
    uint32_t overflow;     /* muestras perdidas por FIFO llena */
    uint8_t quality;       /* 0..100, heurística de calidad de señal */
    bool valid;            /* bpm > 0 */
} axt_max_state_t;

esp_err_t axt_max_init(void);
/** Vacía la FIFO y procesa las muestras. Devuelve false si falló el bus. */
bool axt_max_poll(uint32_t now_ms);
const axt_max_state_t *axt_max_state(void);
const char *axt_max_error_text(axt_max_err_t err);

#ifdef __cplusplus
}
#endif
