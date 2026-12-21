/* Compuerta de decisión de la detección de voz (C puro, sin ESP-IDF). */
#include "axt_voice_gate.h"

#include <stddef.h>

void axt_voice_gate_init(axt_voice_gate_t *gate)
{
    if (gate == NULL) return;
    gate->threshold_percent = AXT_VOICE_GATE_DEFAULT_THRESHOLD;
    gate->pending = false;
    gate->pending_word = 0;
    gate->pending_ms = 0;
    gate->has_accept = false;
    gate->last_accept_ms = 0;
}

void axt_voice_gate_set_threshold(axt_voice_gate_t *gate, uint8_t percent)
{
    if (gate == NULL) return;
    gate->threshold_percent = percent < 50 ? 50 : (percent > 95 ? 95 : percent);
}

uint8_t axt_voice_gate_get_threshold(const axt_voice_gate_t *gate)
{
    return gate != NULL ? gate->threshold_percent : AXT_VOICE_GATE_DEFAULT_THRESHOLD;
}

float axt_voice_gate_threshold(const axt_voice_gate_t *gate, float variant_threshold)
{
    const int percent = gate != NULL ? (int)gate->threshold_percent : (int)AXT_VOICE_GATE_DEFAULT_THRESHOLD;
    return variant_threshold + ((float)(percent - 70) * 0.01f);
}

static axt_voice_gate_result_t accept(axt_voice_gate_t *gate, uint32_t now_ms)
{
    gate->pending = false;
    gate->has_accept = true;
    gate->last_accept_ms = now_ms;
    return AXT_VOICE_GATE_ACCEPT;
}

axt_voice_gate_result_t axt_voice_gate_evaluate(axt_voice_gate_t *gate, uint8_t word,
                                                float score, float variant_threshold,
                                                uint16_t peak_rms, uint16_t background_rms,
                                                uint32_t now_ms)
{
    if (gate == NULL) return AXT_VOICE_GATE_NONE;

    if (gate->pending && (uint32_t)(now_ms - gate->pending_ms) > AXT_VOICE_GATE_CONFIRM_MS) {
        gate->pending = false;
    }

    const float effective = axt_voice_gate_threshold(gate, variant_threshold);
    if (score < effective) return AXT_VOICE_GATE_NONE;

    if (peak_rms < AXT_VOICE_GATE_MIN_RMS) return AXT_VOICE_GATE_REJECT_LEVEL;
    if (background_rms > 0 &&
        (uint32_t)peak_rms * AXT_VOICE_GATE_SNR_DEN <
            (uint32_t)background_rms * AXT_VOICE_GATE_SNR_NUM) {
        return AXT_VOICE_GATE_REJECT_LEVEL;
    }

    if (gate->has_accept &&
        (uint32_t)(now_ms - gate->last_accept_ms) < AXT_VOICE_GATE_COOLDOWN_MS) {
        return AXT_VOICE_GATE_REJECT_COOLDOWN;
    }

    if (score >= effective + AXT_VOICE_GATE_CONFIRM_MARGIN) {
        return accept(gate, now_ms);
    }

    /* Score borderline: una segunda detección dentro de la ventana confirma. */
    if (gate->pending) {
        return accept(gate, now_ms);
    }

    gate->pending = true;
    gate->pending_word = word;
    gate->pending_ms = now_ms;
    return AXT_VOICE_GATE_WAIT_CONFIRM;
}

const char *axt_voice_gate_result_name(axt_voice_gate_result_t result)
{
    switch (result) {
    case AXT_VOICE_GATE_ACCEPT: return "aceptada";
    case AXT_VOICE_GATE_WAIT_CONFIRM: return "esperando_confirmacion";
    case AXT_VOICE_GATE_REJECT_LEVEL: return "rechazada_nivel";
    case AXT_VOICE_GATE_REJECT_COOLDOWN: return "rechazada_intervalo";
    default: return "nada";
    }
}
