/*
 * Táctil SPD2010 (0x53, registros de 16 bits en el bus I²C compartido).
 * La secuencia de registros sigue el ejemplo ESP-IDF oficial de Waveshare
 * para esta placa (Touch_SPD2010.c).
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

#define AXT_TOUCH_MAX_POINTS 5

typedef struct {
    uint16_t x;
    uint16_t y;
    uint8_t weight;
} axt_touch_point_t;

esp_err_t axt_touch_init(void);

/** Lee hasta max puntos. Devuelve el número de puntos activos (0 si no hay). */
uint8_t axt_touch_read(axt_touch_point_t *points, uint8_t max_points);

#ifdef __cplusplus
}
#endif
