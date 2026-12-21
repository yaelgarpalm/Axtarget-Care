/*
 * Eventos del dispositivo con fecha, confianza y acuse de recibo.
 * Se guardan en RAM (anillo de 64) y en el registro persistente de SPIFFS.
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

#define AXT_EVENTS_MAX 64

typedef enum {
    AXT_EVT_NONE = 0,
    AXT_EVT_FALL = 1,              /* caída confirmada */
    AXT_EVT_VOICE_HELP = 2,        /* solicitud de ayuda por voz */
    AXT_EVT_MANUAL_HELP = 3,       /* botón táctil de ayuda */
    AXT_EVT_FALL_CANCELLED = 4,    /* el usuario canceló la alerta */
    AXT_EVT_SYSTEM = 5,            /* evento técnico */
} axt_event_type_t;

typedef struct {
    uint32_t id;
    uint8_t type;
    uint8_t flags;
    int64_t epoch_s;
    uint16_t confidence;   /* 0..1000 (voz) o 1000 (caída/manual) */
    uint16_t peak_mg;      /* pico de aceleración, 0 si no aplica */
    uint8_t rotation_deg;  /* cambio de postura, 0 si no aplica */
    bool acked;
} axt_event_t;

esp_err_t axt_events_init(void);
uint32_t axt_events_push(axt_event_type_t type, uint16_t confidence, uint16_t peak_mg,
                         uint8_t rotation_deg);

int axt_events_count(void);
/** index 0 = el más reciente. */
bool axt_events_get(int index, axt_event_t *out);
bool axt_events_get_by_id(uint32_t id, axt_event_t *out);
esp_err_t axt_events_ack(uint32_t id);
int axt_events_pending(void);
uint32_t axt_events_last_id(void);
const axt_event_t *axt_events_latest(void);
void axt_events_clear(void);

const char *axt_event_type_name(uint8_t type);

#ifdef __cplusplus
}
#endif
