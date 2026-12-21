/*
 * BLE de AxTarget Care sobre NimBLE.
 *
 * - Servicio heredado idéntico al del UNO Q (compatibilidad con la app actual).
 * - Servicio extendido con estado, constantes vitales, eventos, acuse de
 *   recibo, configuración, hora, comandos, información y red.
 *
 * Exige enlace cifrado (emparejamiento) antes de aceptar comandos, igual que
 * el modelo de seguridad de la app.
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"
#include "axt_ble_proto.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    void (*on_command)(uint8_t command);
    void (*on_ack)(uint32_t event_id);
    void (*on_config)(const axt_config_packet_t *config);
    void (*on_time)(int64_t epoch_s);
    void (*on_net_credentials)(const char *ssid, const char *password);
} axt_ble_callbacks_t;

esp_err_t axt_ble_init(const axt_ble_callbacks_t *callbacks);
bool axt_ble_connected(void);
bool axt_ble_secured(void);

void axt_ble_notify_status(const axt_status_packet_t *status);
void axt_ble_notify_vitals(const axt_vitals_packet_t *vitals);
void axt_ble_notify_event(const axt_event_packet_t *event);

/** Texto que devuelve la característica NET (IP, huella y URL). */
void axt_ble_set_net_info(const char *info);
/** Actualiza el contador heredado de caídas y lo notifica. */
void axt_ble_set_fall_count(uint32_t count);
/** Guarda la configuración que se devuelve por lectura. */
void axt_ble_set_config(const axt_config_packet_t *config);

#ifdef __cplusplus
}
#endif
