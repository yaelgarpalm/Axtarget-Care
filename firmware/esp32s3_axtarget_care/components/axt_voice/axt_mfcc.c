/*
 * MFCC en C puro: FFT radix-2 de 512 puntos, 26 filtros mel y DCT-II.
 * Se inicializan tablas una sola vez (tarea única) para ahorrar CPU.
 */
#include "axt_mfcc.h"

#include <math.h>
#include <string.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

#define FFT_N 512
#define N_MEL 26
#define N_BINS (FFT_N / 2 + 1)

static float s_hann[AXT_MFCC_FRAME];
static float s_re[FFT_N];
static float s_im[FFT_N];
static float s_tw_re[FFT_N / 2];
static float s_tw_im[FFT_N / 2];
static float s_mel[N_MEL][N_BINS];
static float s_dct[AXT_MFCC_COEFFS][N_MEL];
static int s_init;

static void init_tables(void)
{
    for (int i = 0; i < AXT_MFCC_FRAME; i++) {
        s_hann[i] = 0.5f - 0.5f * cosf(2.0f * (float)M_PI * (float)i / (float)(AXT_MFCC_FRAME - 1));
    }
    for (int i = 0; i < FFT_N / 2; i++) {
        s_tw_re[i] = cosf(-2.0f * (float)M_PI * (float)i / (float)FFT_N);
        s_tw_im[i] = sinf(-2.0f * (float)M_PI * (float)i / (float)FFT_N);
    }

    /* Banco mel triangular. */
    const float fmin = 20.0f, fmax = 7600.0f;
    float mel_min = 2595.0f * log10f(1.0f + fmin / 700.0f);
    float mel_max = 2595.0f * log10f(1.0f + fmax / 700.0f);
    float mel_pts[N_MEL + 2];
    int bin_pts[N_MEL + 2];
    for (int m = 0; m < N_MEL + 2; m++) {
        mel_pts[m] = mel_min + (mel_max - mel_min) * (float)m / (float)(N_MEL + 1);
        float hz = 700.0f * (powf(10.0f, mel_pts[m] / 2595.0f) - 1.0f);
        int b = (int)floorf((FFT_N + 1) * hz / (float)AXT_MFCC_SAMPLE_RATE);
        if (b < 0) b = 0;
        if (b > N_BINS - 1) b = N_BINS - 1;
        bin_pts[m] = b;
    }
    memset(s_mel, 0, sizeof(s_mel));
    for (int m = 1; m <= N_MEL; m++) {
        int left = bin_pts[m - 1], center = bin_pts[m], right = bin_pts[m + 1];
        for (int k = left; k < center; k++) {
            if (center > left) s_mel[m - 1][k] = (float)(k - left) / (float)(center - left);
        }
        for (int k = center; k <= right && k < N_BINS; k++) {
            if (right > center) s_mel[m - 1][k] = (float)(right - k) / (float)(right - center);
        }
    }

    /* DCT-II ortonormal. */
    for (int c = 0; c < AXT_MFCC_COEFFS; c++) {
        float scale = (c == 0) ? sqrtf(1.0f / N_MEL) : sqrtf(2.0f / N_MEL);
        for (int m = 0; m < N_MEL; m++) {
            s_dct[c][m] = scale * cosf((float)M_PI * (float)c * ((float)m + 0.5f) / (float)N_MEL);
        }
    }
    s_init = 1;
}

static void fft(float *re, float *im)
{
    /* Reordenamiento por inversión de bits. */
    for (int i = 1, j = 0; i < FFT_N; i++) {
        int bit = FFT_N >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) {
            float tr = re[i];
            re[i] = re[j];
            re[j] = tr;
            float ti = im[i];
            im[i] = im[j];
            im[j] = ti;
        }
    }
    for (int len = 2; len <= FFT_N; len <<= 1) {
        int half = len >> 1;
        int step = FFT_N / len;
        for (int i = 0; i < FFT_N; i += len) {
            for (int k = 0; k < half; k++) {
                float wr = s_tw_re[k * step];
                float wi = s_tw_im[k * step];
                float ur = re[i + k], ui = im[i + k];
                float vr = re[i + k + half] * wr - im[i + k + half] * wi;
                float vi = re[i + k + half] * wi + im[i + k + half] * wr;
                re[i + k] = ur + vr;
                im[i + k] = ui + vi;
                re[i + k + half] = ur - vr;
                im[i + k + half] = ui - vi;
            }
        }
    }
}

void axt_mfcc_frame(const int16_t *pcm, float out[AXT_MFCC_COEFFS])
{
    if (!s_init) init_tables();
    float sum = 0.0f;
    for (int i = 0; i < FFT_N; i++) {
        float v = (float)pcm[i] / 32768.0f;
        sum += v;
        s_re[i] = v * s_hann[i];
        s_im[i] = 0.0f;
    }
    /* Quita el nivel continuo (el micrófono tiene offset). */
    float dc = sum / (float)FFT_N;
    for (int i = 0; i < FFT_N; i++) s_re[i] -= dc * s_hann[i];
    fft(s_re, s_im);

    float power[N_BINS];
    for (int k = 0; k < N_BINS; k++) power[k] = s_re[k] * s_re[k] + s_im[k] * s_im[k];

    float logmel[N_MEL];
    for (int m = 0; m < N_MEL; m++) {
        float e = 0.0f;
        for (int k = 0; k < N_BINS; k++) e += s_mel[m][k] * power[k];
        logmel[m] = logf(e + 1e-10f);
    }
    for (int c = 0; c < AXT_MFCC_COEFFS; c++) {
        float acc = 0.0f;
        for (int m = 0; m < N_MEL; m++) acc += s_dct[c][m] * logmel[m];
        out[c] = acc;
    }
}

void axt_mfcc_features(const int16_t *pcm, float out[AXT_MFCC_FEATURES])
{
    float frames[AXT_MFCC_FRAMES][AXT_MFCC_COEFFS];
    for (int f = 0; f < AXT_MFCC_FRAMES; f++) {
        axt_mfcc_frame(pcm + f * AXT_MFCC_HOP, frames[f]);
    }

    /* Agrupación temporal 10 x 5. */
    float pooled[AXT_MFCC_BLOCKS][AXT_MFCC_COEFFS];
    for (int b = 0; b < AXT_MFCC_BLOCKS; b++) {
        for (int c = 0; c < AXT_MFCC_COEFFS; c++) {
            float acc = 0.0f;
            for (int k = 0; k < AXT_MFCC_FRAMES / AXT_MFCC_BLOCKS; k++) {
                acc += frames[b * (AXT_MFCC_FRAMES / AXT_MFCC_BLOCKS) + k][c];
            }
            pooled[b][c] = acc / (float)(AXT_MFCC_FRAMES / AXT_MFCC_BLOCKS);
        }
    }

    /* Media cepstral: quita el nivel y el color del micrófono. */
    float mean[AXT_MFCC_COEFFS] = {0};
    for (int b = 0; b < AXT_MFCC_BLOCKS; b++)
        for (int c = 0; c < AXT_MFCC_COEFFS; c++) mean[c] += pooled[b][c];
    for (int c = 0; c < AXT_MFCC_COEFFS; c++) mean[c] /= (float)AXT_MFCC_BLOCKS;

    for (int b = 0; b < AXT_MFCC_BLOCKS; b++) {
        for (int c = 0; c < AXT_MFCC_COEFFS; c++) {
            out[b * AXT_MFCC_COEFFS + c] = pooled[b][c] - mean[c];
        }
    }
}
