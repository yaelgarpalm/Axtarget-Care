/*
 * Red del dispositivo: Wi-Fi (STA con respaldo de punto de acceso) y servidor
 * HTTPS local compatible con la API del UNO Q:
 *   GET  /health            sin autenticación
 *   GET  /api/v1/sensor     Bearer token
 *   GET  /api/v1/stats      Bearer token
 *   POST /api/v1/sensor     acepta una lectura (Bearer token)
 *
 * TLS con certificado autofirmado generado en la compilación; la app fija la
 * huella SHA-256 publicada por BLE.
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

#define AXT_NET_PORT 8081

esp_err_t axt_net_init(void);
bool axt_net_connected(void);
const char *axt_net_ip(void);
bool axt_net_ap_mode(void);
/** Huella SHA-256 del certificado en hexadecimal (64 caracteres). */
const char *axt_net_fingerprint(void);
/** Token Bearer vigente (se genera y guarda en NVS la primera vez). */
const char *axt_net_token(void);
/** URL base que debe usar la app. */
void axt_net_base_url(char *out, size_t len);
/** Cambia las credenciales Wi-Fi y reconecta. */
esp_err_t axt_net_set_credentials(const char *ssid, const char *password);
/** Envía una solicitud de actualización de estado al BLE (texto INFO/NET). */
void axt_net_publish_ble_info(void);
/** Última lectura recibida por POST (contador para /stats). */
uint32_t axt_net_posted_readings(void);

#ifdef __cplusplus
}
#endif
