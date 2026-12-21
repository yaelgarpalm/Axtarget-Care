/*
 * Votación temporal: una detección solo se acepta si la clase objetivo
 * aparece al menos 2 veces en las últimas 3 ventanas con confianza mínima.
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define AXT_VOTE_SLOTS 3
#define AXT_VOTE_NEEDED 2

typedef struct {
    uint8_t classes[AXT_VOTE_SLOTS];
    uint16_t confs[AXT_VOTE_SLOTS];
    uint8_t count;
    uint8_t next;
} axt_vote_t;

void axt_vote_reset(axt_vote_t *v);
/** Añade una ventana; devuelve true si se alcanza la votación de `target`. */
bool axt_vote_push(axt_vote_t *v, uint8_t cls, uint16_t conf, uint8_t target, uint16_t min_conf);

#ifdef __cplusplus
}
#endif
