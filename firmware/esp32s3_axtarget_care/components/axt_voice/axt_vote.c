#include "axt_vote.h"

#include <string.h>

void axt_vote_reset(axt_vote_t *v)
{
    if (v == NULL) return;
    memset(v, 0, sizeof(*v));
}

bool axt_vote_push(axt_vote_t *v, uint8_t cls, uint16_t conf, uint8_t target, uint16_t min_conf)
{
    if (v == NULL) return false;
    v->classes[v->next] = cls;
    v->confs[v->next] = conf;
    v->next = (uint8_t)((v->next + 1) % AXT_VOTE_SLOTS);
    if (v->count < AXT_VOTE_SLOTS) v->count++;

    int hits = 0;
    for (int i = 0; i < v->count; i++) {
        if (v->classes[i] == target && v->confs[i] >= min_conf) hits++;
    }
    if (hits >= AXT_VOTE_NEEDED) {
        /* Reinicia para no repetir el mismo evento en cada ventana. */
        axt_vote_reset(v);
        return true;
    }
    return false;
}
