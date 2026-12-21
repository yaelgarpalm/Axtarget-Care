/*
 * Detector de caídas de AxTarget Care.
 *
 * Port de arduino/AxTargetUnoQPulsera/sketch/caida.h, sin dependencias de
 * Arduino ni de ESP-IDF, para poder compilarlo y probarlo en el PC. Se amplía
 * con giroscopio y una ruta de impacto directo para el QMI8658 del S3.
 *
 * Una caída se confirma en cuatro pasos:
 *   1. Caída libre: |a| < libre_mg durante libre_min muestras, o impacto
 *      directo |a| > impacto_directo_mg sin fase de caída libre.
 *   2. Impacto:     |a| > impacto_mg dentro de ventana_ms.
 *   3. Quietud:     tras asentar_ms, durante quieto_ms el módulo varía menos
 *                   de quieto_rango_mg (y, si hay giroscopio, gira menos de
 *                   gyro_quieto_dps).
 *   4. Postura:     la dirección de la gravedad gira al menos giro_min_deg.
 *
 * Unidades: aceleración en milli-g (1 g = 1000), tiempo en milisegundos,
 * velocidad angular en grados por segundo.
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    int32_t  libre_mg;        /* por debajo: caída libre (500 = 0.5 g) */
    uint8_t  libre_min;       /* muestras seguidas (2 a 50 Hz = 40 ms) */
    int32_t  impacto_mg;      /* por encima tras la caída libre (2500 = 2.5 g) */
    int32_t  impacto_directo_mg; /* impacto alto sin caída libre previa (3000 = 3 g) */
    uint32_t ventana_ms;      /* el impacto debe llegar dentro de este tiempo */
    uint32_t asentar_ms;      /* rebotes ignorados tras el golpe */
    uint32_t quieto_ms;       /* ventana de quietud */
    int32_t  quieto_rango_mg; /* max - min de |a| permitido */
    float    giro_min_deg;    /* cambio de postura mínimo */
    float    gyro_quieto_dps; /* giro medio máximo durante la quietud (0 = no usar) */
} axt_fall_config_t;

typedef enum {
    AXT_FALL_NADA = 0,
    AXT_FALL_CAIDA,
    AXT_FALL_DESCARTADA_MOVIMIENTO,
    AXT_FALL_DESCARTADA_POSTURA,
} axt_fall_result_t;

typedef struct {
    axt_fall_config_t cfg;
    int estado;
    uint8_t libre_n;
    uint32_t libre_t;
    uint32_t impacto_t;
    bool g_init;
    float gx, gy, gz;
    float antes_x, antes_y, antes_z;
    int32_t pico;
    int32_t min_mag, max_mag, rango;
    float sum_x, sum_y, sum_z;
    float sum_gyro;
    uint32_t n;
    float giro;
    float gyro_pico;
    float gyro_medio;
} axt_fall_detector_t;

/** Configuración por defecto: base del UNO Q ajustada al QMI8658. */
axt_fall_config_t axt_fall_default_config(void);

void axt_fall_init(axt_fall_detector_t *det, const axt_fall_config_t *cfg);
void axt_fall_reset(axt_fall_detector_t *det);

/** Procesa una muestra del acelerómetro en milli-g. */
axt_fall_result_t axt_fall_process(axt_fall_detector_t *det, int32_t x, int32_t y, int32_t z,
                                   uint32_t now_ms);

/**
 * Procesa aceleración y velocidad angular (dps). Si el giroscopio no está
 * disponible, usa axt_fall_process().
 */
axt_fall_result_t axt_fall_process_gyro(axt_fall_detector_t *det, int32_t x, int32_t y, int32_t z,
                                        float gx_dps, float gy_dps, float gz_dps, uint32_t now_ms);

/** true mientras se analiza un posible golpe. */
bool axt_fall_analyzing(const axt_fall_detector_t *det);

int32_t axt_fall_peak_mg(const axt_fall_detector_t *det);
int32_t axt_fall_range_mg(const axt_fall_detector_t *det);
float axt_fall_rotation_deg(const axt_fall_detector_t *det);
float axt_fall_gyro_peak_dps(const axt_fall_detector_t *det);
bool axt_fall_reference_ready(const axt_fall_detector_t *det);
float axt_fall_reference_angle_deg(const axt_fall_detector_t *det, int32_t x, int32_t y, int32_t z);
const char *axt_fall_phase_name(const axt_fall_detector_t *det);

/** Texto corto del resultado, para registros. */
const char *axt_fall_result_name(axt_fall_result_t result);

#ifdef __cplusplus
}
#endif
