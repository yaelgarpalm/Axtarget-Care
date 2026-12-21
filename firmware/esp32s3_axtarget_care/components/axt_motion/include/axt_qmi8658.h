/*
 * QMI8658 (0x6B): acelerómetro ±8 g (4096 LSB/g) y giroscopio ±512 dps.
 * Registros y secuencia de encendido según el datasheet QMI8658A y el
 * ejemplo ESP-IDF de Waveshare.
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    int32_t ax_mg, ay_mg, az_mg;   /* milli-g */
    int32_t mag_mg;                /* |a| */
    float gx_dps, gy_dps, gz_dps;  /* grados por segundo, calibrados */
    int16_t raw_acc[3];
    int16_t raw_gyr[3];
} axt_imu_sample_t;

esp_err_t axt_qmi_init(void);
bool axt_qmi_present(void);
esp_err_t axt_qmi_read(axt_imu_sample_t *sample);

/** Promedia el giroscopio en reposo para quitar el sesgo. */
esp_err_t axt_qmi_calibrate(uint16_t samples);

#ifdef __cplusplus
}
#endif
