#include "axt_model.h"

#include <math.h>
#include <string.h>

static uint16_t rd_u16(const uint8_t *p)
{
    return (uint16_t)(p[0] | (p[1] << 8));
}

static uint32_t rd_u32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static float rd_f32(const uint8_t *p)
{
    uint32_t v = rd_u32(p);
    float f;
    memcpy(&f, &v, sizeof(f));
    return f;
}

size_t axt_model_blob_size(uint16_t n_in, uint16_t n_hidden, uint16_t n_out)
{
    return AXT_MODEL_HEADER_BYTES + (size_t)n_hidden * n_in + (size_t)n_hidden * sizeof(float) +
           (size_t)n_out * n_hidden + (size_t)n_out * sizeof(float);
}

bool axt_model_parse(const uint8_t *blob, size_t len, axt_model_t *out)
{
    if (blob == NULL || out == NULL || len < AXT_MODEL_HEADER_BYTES) return false;
    if (rd_u32(blob) != AXT_MODEL_MAGIC || rd_u16(blob + 4) != AXT_MODEL_VERSION) return false;

    const uint16_t n_in = rd_u16(blob + 6);
    const uint16_t n_hidden = rd_u16(blob + 8);
    const uint16_t n_out = rd_u16(blob + 10);
    if (n_in == 0 || n_hidden == 0 || n_out == 0) return false;
    if (len < axt_model_blob_size(n_in, n_hidden, n_out)) return false;

    size_t off = AXT_MODEL_HEADER_BYTES;
    out->n_in = n_in;
    out->n_hidden = n_hidden;
    out->n_out = n_out;
    out->w1_scale = rd_f32(blob + 12);
    out->w2_scale = rd_f32(blob + 16);
    out->w1 = (const int8_t *)(blob + off);
    off += (size_t)n_hidden * n_in;
    out->b1 = (const float *)(const void *)(blob + off);
    off += (size_t)n_hidden * sizeof(float);
    out->w2 = (const int8_t *)(blob + off);
    off += (size_t)n_out * n_hidden;
    out->b2 = (const float *)(const void *)(blob + off);

    /* Las plataformas de 32 bits admiten float alineado a 4; comprobamos. */
    if (((uintptr_t)out->b1 % 4) != 0 || ((uintptr_t)out->b2 % 4) != 0) return false;
    return true;
}

bool axt_model_forward(const axt_model_t *model, const float *x, float *probs)
{
    if (model == NULL || x == NULL || probs == NULL) return false;

    float hidden[64];
    if (model->n_hidden > 64) return false;

    for (int h = 0; h < model->n_hidden; h++) {
        float acc = model->b1[h];
        const int8_t *row = model->w1 + (size_t)h * model->n_in;
        for (int i = 0; i < model->n_in; i++) {
            acc += (float)row[i] * model->w1_scale * x[i];
        }
        hidden[h] = acc > 0.0f ? acc : 0.0f;
    }

    float logits[16];
    if (model->n_out > 16) return false;
    float max = -INFINITY;
    for (int o = 0; o < model->n_out; o++) {
        float acc = model->b2[o];
        const int8_t *row = model->w2 + (size_t)o * model->n_hidden;
        for (int h = 0; h < model->n_hidden; h++) {
            acc += (float)row[h] * model->w2_scale * hidden[h];
        }
        logits[o] = acc;
        if (acc > max) max = acc;
    }
    float sum = 0.0f;
    for (int o = 0; o < model->n_out; o++) {
        probs[o] = expf(logits[o] - max);
        sum += probs[o];
    }
    if (sum <= 0.0f) return false;
    for (int o = 0; o < model->n_out; o++) probs[o] /= sum;
    return true;
}
