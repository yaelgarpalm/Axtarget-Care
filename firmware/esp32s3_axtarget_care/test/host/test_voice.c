/*
 * Pruebas de escritorio del detector de voz:
 * MFCC, formato/ejecución del modelo y votación temporal.
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "axt_mfcc.h"
#include "axt_model.h"
#include "axt_vote.h"

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

static int g_checks;
static int g_fails;

#define CHECK(cond, msg)                                   \
    do {                                                   \
        g_checks++;                                        \
        if (!(cond)) {                                     \
            g_fails++;                                     \
            printf("  FALLO: %s (%s:%d)\n", msg, __FILE__, __LINE__); \
        }                                                  \
    } while (0)

static void test_mfcc_silence(void)
{
    int16_t pcm[AXT_MFCC_WINDOW] = {0};
    float f[AXT_MFCC_FEATURES];
    axt_mfcc_features(pcm, f);
    int finite = 1;
    for (int i = 0; i < AXT_MFCC_FEATURES; i++) finite &= isfinite(f[i]);
    CHECK(finite, "MFCC de silencio debe ser finito");
    /* Tras la CMN, el silencio queda prácticamente plano. */
    float max = 0.0f;
    for (int i = 0; i < AXT_MFCC_FEATURES; i++) max = fmaxf(max, fabsf(f[i]));
    CHECK(max < 1e-3f, "silencio: características cercanas a cero");
}

static void test_mfcc_tone(void)
{
    int16_t pcm[AXT_MFCC_WINDOW];
    for (int i = 0; i < AXT_MFCC_WINDOW; i++) {
        const double t = i / 16000.0;
        /* Tono modulado: un tono estacionario queda plano tras la CMN. */
        const double env = 0.5 + 0.5 * sin(2.0 * M_PI * 3.0 * t);
        pcm[i] = (int16_t)(12000.0 * env * sin(2.0 * M_PI * 1000.0 * t));
    }
    float a[AXT_MFCC_FEATURES], b[AXT_MFCC_FEATURES];
    axt_mfcc_features(pcm, a);
    axt_mfcc_features(pcm, b);
    CHECK(memcmp(a, b, sizeof(a)) == 0, "MFCC determinista");

    float energy = 0.0f;
    for (int i = 0; i < AXT_MFCC_FEATURES; i++) energy += a[i] * a[i];
    CHECK(energy > 1.0f, "tono: energía de características > 0");
}

static void test_model(void)
{
    /* Modelo 2 -> 2 -> 2: la salida 1 gana si x0 > 0. */
    enum { N_IN = 2, N_HID = 2, N_OUT = 2 };
    static uint8_t blob[AXT_MODEL_HEADER_BYTES + N_HID * N_IN + N_HID * 4 + N_OUT * N_HID + N_OUT * 4];
    const uint32_t magic = AXT_MODEL_MAGIC;
    const uint16_t version = AXT_MODEL_VERSION;
    const float s = 1.0f / 127.0f;
    memcpy(blob, &magic, 4);
    memcpy(blob + 4, &version, 2);
    const uint16_t n_in = N_IN, n_hid = N_HID, n_out = N_OUT;
    memcpy(blob + 6, &n_in, 2);
    memcpy(blob + 8, &n_hid, 2);
    memcpy(blob + 10, &n_out, 2);
    memcpy(blob + 12, &s, 4);
    memcpy(blob + 16, &s, 4);
    size_t off = AXT_MODEL_HEADER_BYTES;
    const int8_t w1[N_HID * N_IN] = {127, 0, 0, 127};
    memcpy(blob + off, w1, sizeof(w1));
    off += sizeof(w1);
    const float b1[N_HID] = {0.0f, 0.0f};
    memcpy(blob + off, b1, sizeof(b1));
    off += sizeof(b1);
    const int8_t w2[N_OUT * N_HID] = {127, 0, 0, 127};
    memcpy(blob + off, w2, sizeof(w2));
    off += sizeof(w2);
    const float b2[N_OUT] = {0.0f, 0.0f};
    memcpy(blob + off, b2, sizeof(b2));

    axt_model_t m;
    CHECK(axt_model_parse(blob, sizeof(blob), &m), "parse del modelo válido");
    CHECK(m.n_in == N_IN && m.n_hidden == N_HID && m.n_out == N_OUT, "dimensiones leídas");

    float probs[2];
    const float x1[2] = {1.0f, 0.0f};
    CHECK(axt_model_forward(&m, x1, probs), "forward válido");
    CHECK(probs[0] > probs[1], "clase 0 gana con x=(1,0)");
    const float x2[2] = {0.0f, 1.0f};
    CHECK(axt_model_forward(&m, x2, probs), "forward válido (2)");
    CHECK(probs[1] > probs[0], "clase 1 gana con x=(0,1)");
    CHECK(fabsf(probs[0] + probs[1] - 1.0f) < 1e-4f, "softmax normalizado");

    blob[0] = 0;
    CHECK(!axt_model_parse(blob, sizeof(blob), &m), "rechaza magic inválido");
    CHECK(!axt_model_parse(blob, 8, &m), "rechaza blob corto");
}

static void test_vote(void)
{
    axt_vote_t v;
    axt_vote_reset(&v);
    CHECK(!axt_vote_push(&v, 2, 900, 2, 750), "una sola ventana no alcanza");
    CHECK(axt_vote_push(&v, 2, 800, 2, 750), "dos de tres confirman");
    axt_vote_reset(&v);
    CHECK(!axt_vote_push(&v, 2, 900, 2, 750), "confianza alta (1)");
    CHECK(!axt_vote_push(&v, 1, 900, 2, 750), "voz normal no cuenta");
    CHECK(!axt_vote_push(&v, 2, 700, 2, 750), "confianza por debajo del umbral no cuenta");
    axt_vote_reset(&v);
    axt_vote_push(&v, 2, 800, 2, 750);
    axt_vote_push(&v, 1, 800, 2, 750);
    CHECK(axt_vote_push(&v, 2, 800, 2, 750), "ventanas no consecutivas también votan");
}

int main(void)
{
    printf("== test_voice\n");
    test_mfcc_silence();
    test_mfcc_tone();
    test_model();
    test_vote();
    printf("  %d comprobaciones, %d fallos\n", g_checks, g_fails);
    return g_fails == 0 ? 0 : 1;
}
