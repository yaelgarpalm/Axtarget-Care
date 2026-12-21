/*
 * Pantalla circular 412×412 (SPD2010 por QSPI) y puerto LVGL 8.3.
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"
#include "lvgl.h"

#ifdef __cplusplus
extern "C" {
#endif

esp_err_t axt_display_init(void);

/** Bloquea el acceso a LVGL (mutex recursivo). */
bool axt_display_lock(uint32_t timeout_ms);
void axt_display_unlock(void);

/** Brillo 0..100 con apagado automático opcional. */
void axt_display_set_brightness(uint8_t percent);
uint8_t axt_display_brightness(void);

#ifdef __cplusplus
}
#endif
