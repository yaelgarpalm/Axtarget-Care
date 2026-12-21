/*
 * Pruebas de escritorio de la compuerta de decisión de voz (sin ESP-IDF).
 * Simula candidatos del motor con score, RMS de pico y ruido de fondo.
 */
#include <stdio.h>

#include "axt_voice_gate.h"

static int g_failures = 0;
static int g_checks = 0;

#define CHECK(cond, msg)                                                        \
    do {                                                                        \
        g_checks++;                                                             \
        if (!(cond)) {                                                          \
            g_failures++;                                                       \
            printf("  FALLO %s:%d: %s\n", __FILE__, __LINE__, msg);             \
        }                                                                       \
    } while (0)

#define ANYWHERE (-1.18f)
#define PAUSE (-1.95f)

int main(void)
{
    axt_voice_gate_t g;
    axt_voice_gate_init(&g);
    CHECK(axt_voice_gate_get_threshold(&g) == AXT_VOICE_GATE_DEFAULT_THRESHOLD,
          "umbral inicial 70");
    CHECK(axt_voice_gate_threshold(&g, ANYWHERE) > -1.19f &&
              axt_voice_gate_threshold(&g, ANYWHERE) < -1.17f,
          "umbral efectivo = umbral del variante con 70%");

    printf("frase clara con nivel suficiente\n");
    CHECK(axt_voice_gate_evaluate(&g, 0, -0.40f, ANYWHERE, 1200, 80, 1000) ==
              AXT_VOICE_GATE_ACCEPT,
          "score claro y RMS alto se aceptan de inmediato");

    printf("intervalo refractario de 8 s\n");
    CHECK(axt_voice_gate_evaluate(&g, 1, -0.30f, ANYWHERE, 1500, 80, 2000) ==
              AXT_VOICE_GATE_REJECT_COOLDOWN,
          "no debe repetir alerta dentro de 8 s");
    CHECK(axt_voice_gate_evaluate(&g, 1, -0.30f, ANYWHERE, 1500, 80, 1000 + 7999) ==
              AXT_VOICE_GATE_REJECT_COOLDOWN,
          "a 7,999 s sigue en intervalo");
    CHECK(axt_voice_gate_evaluate(&g, 1, -0.30f, ANYWHERE, 1500, 80, 1000 + 8000) ==
              AXT_VOICE_GATE_ACCEPT,
          "a 8 s exactos se acepta");

    printf("score por debajo del umbral\n");
    axt_voice_gate_init(&g);
    CHECK(axt_voice_gate_evaluate(&g, 0, -1.30f, ANYWHERE, 1200, 80, 1000) ==
              AXT_VOICE_GATE_NONE,
          "score -1.30 con umbral -1.18 no es candidato");

    printf("ajuste de sensibilidad de la interfaz\n");
    axt_voice_gate_init(&g);
    axt_voice_gate_set_threshold(&g, 90);
    CHECK(axt_voice_gate_evaluate(&g, 0, -1.10f, ANYWHERE, 1200, 80, 1000) ==
              AXT_VOICE_GATE_NONE,
          "al 90% un score -1.10 queda por debajo");
    axt_voice_gate_set_threshold(&g, 50);
    CHECK(axt_voice_gate_evaluate(&g, 0, -1.10f, ANYWHERE, 1200, 80, 1000) ==
              AXT_VOICE_GATE_ACCEPT,
          "al 50% un score -1.10 se acepta");
    axt_voice_gate_set_threshold(&g, 200);
    CHECK(axt_voice_gate_get_threshold(&g) == 95, "el umbral se limita a 95");

    printf("score borderline necesita confirmación\n");
    axt_voice_gate_init(&g);
    CHECK(axt_voice_gate_evaluate(&g, 3, -1.05f, ANYWHERE, 1200, 80, 1000) ==
              AXT_VOICE_GATE_WAIT_CONFIRM,
          "score borderline no dispara solo");
    CHECK(axt_voice_gate_evaluate(&g, 3, -1.02f, ANYWHERE, 1200, 80, 2500) ==
              AXT_VOICE_GATE_ACCEPT,
          "segunda detección dentro de 3,5 s confirma");

    printf("confirmación caducada\n");
    axt_voice_gate_init(&g);
    CHECK(axt_voice_gate_evaluate(&g, 4, -1.05f, ANYWHERE, 1200, 80, 1000) ==
              AXT_VOICE_GATE_WAIT_CONFIRM,
          "primer borderline queda pendiente");
    CHECK(axt_voice_gate_evaluate(&g, 4, -1.05f, ANYWHERE, 1200, 80, 1000 + 3501) ==
              AXT_VOICE_GATE_WAIT_CONFIRM,
          "pasado 3,5 s la repetición vuelve a quedar pendiente, no confirma");
    CHECK(axt_voice_gate_evaluate(&g, 4, -1.05f, ANYWHERE, 1200, 80, 1000 + 5000) ==
              AXT_VOICE_GATE_ACCEPT,
          "una repetición cercana a la segunda sí confirma");

    printf("nivel de audio y ruido de fondo\n");
    axt_voice_gate_init(&g);
    CHECK(axt_voice_gate_evaluate(&g, 0, -0.50f, ANYWHERE, 120, 40, 1000) ==
              AXT_VOICE_GATE_REJECT_LEVEL,
          "RMS de pico por debajo del mínimo se rechaza");
    CHECK(axt_voice_gate_evaluate(&g, 0, -0.50f, ANYWHERE, 1000, 800, 1000) ==
              AXT_VOICE_GATE_REJECT_LEVEL,
          "voz que no supera 1,5x el fondo se rechaza");
    CHECK(axt_voice_gate_evaluate(&g, 0, -0.50f, ANYWHERE, 1300, 800, 1000) ==
              AXT_VOICE_GATE_ACCEPT,
          "voz 1,6x el fondo se acepta");
    axt_voice_gate_init(&g);
    CHECK(axt_voice_gate_evaluate(&g, 0, -0.50f, PAUSE, 400, 0, 1000) ==
              AXT_VOICE_GATE_ACCEPT,
          "sin historial de fondo solo se exige el mínimo absoluto");

    printf("contexto después de pausa\n");
    axt_voice_gate_init(&g);
    CHECK(axt_voice_gate_threshold(&g, PAUSE) < -1.94f &&
              axt_voice_gate_threshold(&g, PAUSE) > -1.96f,
          "umbral de pausa = -1,95 al 70%");
    CHECK(axt_voice_gate_evaluate(&g, 2, -1.20f, PAUSE, 1000, 100, 1000) ==
              AXT_VOICE_GATE_ACCEPT,
          "score -1.20 acepta con umbral de pausa");

    printf("\n%d comprobaciones, %d fallos\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
