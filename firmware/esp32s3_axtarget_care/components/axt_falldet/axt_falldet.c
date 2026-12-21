/*
 * Port a C de caida.h (UNO Q). Se conserva la lógica y los umbrales; la única
 * ampliación es el uso opcional del giroscopio para detectar movimiento
 * durante la ventana de quietud (giro continuo sin cambio de postura).
 */
#include "axt_falldet.h"

#include <math.h>
#include <stddef.h>

enum {
    ESTADO_NORMAL = 0,
    ESTADO_LIBRE,
    ESTADO_ASENTANDO,
    ESTADO_OBSERVANDO,
};

axt_fall_config_t axt_fall_default_config(void)
{
    axt_fall_config_t c = {
        .libre_mg = 600,
        .libre_min = 2,
        .impacto_mg = 1800,
        .impacto_directo_mg = 2500,
        .ventana_ms = 1000,
        .asentar_ms = 500,
        .quieto_ms = 1200,
        .quieto_rango_mg = 800,
        .giro_min_deg = 20.0f,
        .gyro_quieto_dps = 80.0f,
    };
    return c;
}

void axt_fall_reset(axt_fall_detector_t *det)
{
    if (det == NULL) return;
    det->estado = ESTADO_NORMAL;
    det->libre_n = 0;
    det->g_init = false;
    det->pico = 0;
    det->rango = 0;
    det->giro = 0.0f;
    det->gyro_pico = 0.0f;
    det->gyro_medio = 0.0f;
    det->n = 0;
}

void axt_fall_init(axt_fall_detector_t *det, const axt_fall_config_t *cfg)
{
    if (det == NULL) return;
    det->cfg = (cfg != NULL) ? *cfg : axt_fall_default_config();
    axt_fall_reset(det);
}

static float angulo(float ax, float ay, float az, float bx, float by, float bz)
{
    const float na = sqrtf(ax * ax + ay * ay + az * az);
    const float nb = sqrtf(bx * bx + by * by + bz * bz);
    if (na < 1.0f || nb < 1.0f) return 0.0f;
    float c = (ax * bx + ay * by + az * bz) / (na * nb);
    if (c > 1.0f) c = 1.0f;
    if (c < -1.0f) c = -1.0f;
    return acosf(c) * 57.29578f;
}

static void volver_a_normal(axt_fall_detector_t *det)
{
    det->estado = ESTADO_NORMAL;
    det->libre_n = 0;
}

axt_fall_result_t axt_fall_process(axt_fall_detector_t *det, int32_t x, int32_t y, int32_t z,
                                   uint32_t now_ms)
{
    return axt_fall_process_gyro(det, x, y, z, 0.0f, 0.0f, 0.0f, now_ms);
}

axt_fall_result_t axt_fall_process_gyro(axt_fall_detector_t *det, int32_t x, int32_t y, int32_t z,
                                        float gx_dps, float gy_dps, float gz_dps, uint32_t now_ms)
{
    if (det == NULL) return AXT_FALL_NADA;
    const axt_fall_config_t *cfg = &det->cfg;
    const int32_t mag = (int32_t)(sqrtf((float)x * x + (float)y * y + (float)z * z) + 0.5f);
    const float gyro_mag = sqrtf(gx_dps * gx_dps + gy_dps * gy_dps + gz_dps * gz_dps);

    switch (det->estado) {
    case ESTADO_NORMAL:
        /* Gravedad de referencia: promedio lento de la postura habitual. */
        if (!det->g_init) {
            det->gx = (float)x;
            det->gy = (float)y;
            det->gz = (float)z;
            det->g_init = true;
        } else if (mag > cfg->impacto_directo_mg) {
            det->antes_x = det->gx;
            det->antes_y = det->gy;
            det->antes_z = det->gz;
            det->estado = ESTADO_ASENTANDO;
            det->impacto_t = now_ms;
            det->pico = mag;
            det->gyro_pico = gyro_mag;
            return AXT_FALL_NADA;
        } else if (mag > cfg->libre_mg) {
            det->gx += 0.1f * ((float)x - det->gx);
            det->gy += 0.1f * ((float)y - det->gy);
            det->gz += 0.1f * ((float)z - det->gz);
        }
        if (mag < cfg->libre_mg) {
            if (det->libre_n == 0) {
                det->antes_x = det->gx;
                det->antes_y = det->gy;
                det->antes_z = det->gz;
            }
            if (++det->libre_n >= cfg->libre_min) {
                det->estado = ESTADO_LIBRE;
                det->libre_t = now_ms;
                det->pico = mag;
                det->gyro_pico = gyro_mag;
            }
        } else {
            det->libre_n = 0;
        }
        return AXT_FALL_NADA;

    case ESTADO_LIBRE:
        if (mag > det->pico) det->pico = mag;
        if (gyro_mag > det->gyro_pico) det->gyro_pico = gyro_mag;
        if (mag > cfg->impacto_mg) {
            det->estado = ESTADO_ASENTANDO;
            det->impacto_t = now_ms;
        } else if (now_ms - det->libre_t > cfg->ventana_ms) {
            volver_a_normal(det);   /* sin impacto: salto o movimiento */
        }
        return AXT_FALL_NADA;

    case ESTADO_ASENTANDO:
        if (mag > det->pico) det->pico = mag;
        if (gyro_mag > det->gyro_pico) det->gyro_pico = gyro_mag;
        if (now_ms - det->impacto_t >= cfg->asentar_ms) {
            det->estado = ESTADO_OBSERVANDO;
            det->min_mag = det->max_mag = mag;
            det->sum_x = det->sum_y = det->sum_z = 0.0f;
            det->sum_gyro = 0.0f;
            det->n = 0;
        }
        return AXT_FALL_NADA;

    case ESTADO_OBSERVANDO: {
        if (mag < det->min_mag) det->min_mag = mag;
        if (mag > det->max_mag) det->max_mag = mag;
        det->sum_x += (float)x;
        det->sum_y += (float)y;
        det->sum_z += (float)z;
        det->sum_gyro += gyro_mag;
        det->n++;
        if (now_ms - det->impacto_t < cfg->asentar_ms + cfg->quieto_ms) return AXT_FALL_NADA;

        det->rango = det->max_mag - det->min_mag;
        const float dx = det->sum_x / (float)det->n;
        const float dy = det->sum_y / (float)det->n;
        const float dz = det->sum_z / (float)det->n;
        det->giro = angulo(det->antes_x, det->antes_y, det->antes_z, dx, dy, dz);
        det->gyro_medio = det->sum_gyro / (float)det->n;
        /* La nueva postura es la referencia de aquí en adelante. */
        det->gx = dx;
        det->gy = dy;
        det->gz = dz;
        volver_a_normal(det);

        if (det->rango > cfg->quieto_rango_mg) return AXT_FALL_DESCARTADA_MOVIMIENTO;
        /* Giro continuo sin cambiar la postura: manipulación del equipo. */
        if (cfg->gyro_quieto_dps > 0.0f && det->gyro_medio > cfg->gyro_quieto_dps) {
            return AXT_FALL_DESCARTADA_MOVIMIENTO;
        }
        if (det->giro < cfg->giro_min_deg) return AXT_FALL_DESCARTADA_POSTURA;
        return AXT_FALL_CAIDA;
    }
    default:
        break;
    }
    return AXT_FALL_NADA;
}

bool axt_fall_analyzing(const axt_fall_detector_t *det)
{
    return det != NULL && det->estado != ESTADO_NORMAL;
}

int32_t axt_fall_peak_mg(const axt_fall_detector_t *det) { return det ? det->pico : 0; }
int32_t axt_fall_range_mg(const axt_fall_detector_t *det) { return det ? det->rango : 0; }
float axt_fall_rotation_deg(const axt_fall_detector_t *det) { return det ? det->giro : 0.0f; }
float axt_fall_gyro_peak_dps(const axt_fall_detector_t *det) { return det ? det->gyro_pico : 0.0f; }
bool axt_fall_reference_ready(const axt_fall_detector_t *det) { return det != NULL && det->g_init; }

float axt_fall_reference_angle_deg(const axt_fall_detector_t *det, int32_t x, int32_t y, int32_t z)
{
    if (det == NULL || !det->g_init) return 0.0f;
    return angulo(det->gx, det->gy, det->gz, (float)x, (float)y, (float)z);
}

const char *axt_fall_phase_name(const axt_fall_detector_t *det)
{
    if (det == NULL || !det->g_init) return "capturando base";
    switch (det->estado) {
    case ESTADO_NORMAL: return "vigilando";
    case ESTADO_LIBRE: return "caida libre";
    case ESTADO_ASENTANDO: return "impacto/reposo";
    case ESTADO_OBSERVANDO: return "postura final";
    default: return "inicializando";
    }
}

const char *axt_fall_result_name(axt_fall_result_t result)
{
    switch (result) {
    case AXT_FALL_CAIDA: return "caida";
    case AXT_FALL_DESCARTADA_MOVIMIENTO: return "descartada_movimiento";
    case AXT_FALL_DESCARTADA_POSTURA: return "descartada_postura";
    default: return "nada";
    }
}
