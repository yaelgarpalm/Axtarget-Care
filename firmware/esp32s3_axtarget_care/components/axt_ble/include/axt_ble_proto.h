/*
 * Protocolo BLE de AxTarget Care, versión 2.
 *
 * Las tres características heredadas (pulso uint16 LE, SpO₂ uint8, caídas
 * uint32 LE) se mantienen intactas para compatibilidad con la app actual.
 * Los paquetes de este archivo pertenecen al servicio extendido.
 *
 * Todo va en little-endian.
 */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ---- Servicio heredado ---- */
#define AXT_UUID_LEGACY_SVC "6b9f0001-6e2a-4f72-a11d-545a696e6461"
#define AXT_UUID_LEGACY_BPM "6b9f0002-6e2a-4f72-a11d-545a696e6461"
#define AXT_UUID_LEGACY_SPO2 "6b9f0003-6e2a-4f72-a11d-545a696e6461"
#define AXT_UUID_LEGACY_FALLS "6b9f0004-6e2a-4f72-a11d-545a696e6461"

/* ---- Servicio extendido ---- */
#define AXT_UUID_EXT_SVC "6b9f0010-6e2a-4f72-a11d-545a696e6461"
#define AXT_UUID_EXT_STATUS "6b9f0011-6e2a-4f72-a11d-545a696e6461"
#define AXT_UUID_EXT_VITALS "6b9f0012-6e2a-4f72-a11d-545a696e6461"
#define AXT_UUID_EXT_EVENTS "6b9f0013-6e2a-4f72-a11d-545a696e6461"
#define AXT_UUID_EXT_ACK "6b9f0014-6e2a-4f72-a11d-545a696e6461"
#define AXT_UUID_EXT_CONFIG "6b9f0015-6e2a-4f72-a11d-545a696e6461"
#define AXT_UUID_EXT_TIME "6b9f0016-6e2a-4f72-a11d-545a696e6461"
#define AXT_UUID_EXT_COMMAND "6b9f0017-6e2a-4f72-a11d-545a696e6461"
#define AXT_UUID_EXT_INFO "6b9f0018-6e2a-4f72-a11d-545a696e6461"
#define AXT_UUID_EXT_NET "6b9f0019-6e2a-4f72-a11d-545a696e6461"

#define AXT_PROTO_STATUS_LEN 20
#define AXT_PROTO_VITALS_LEN 12
#define AXT_PROTO_EVENT_LEN 16
#define AXT_PROTO_CONFIG_LEN 16
#define AXT_PROTO_ACK_LEN 4
#define AXT_PROTO_TIME_LEN 8

/* Estados del dispositivo. */
enum {
    AXT_STATE_IDLE = 0,
    AXT_STATE_MONITORING = 1,
    AXT_STATE_FALL_ALERT = 2,
    AXT_STATE_HELP_ALERT = 3,
    AXT_STATE_ERROR = 4,
};

/* Bits de axt_status_packet_t.flags */
enum {
    AXT_STATUS_MONITORING = 1u << 0,
    AXT_STATUS_FALL_ENABLED = 1u << 1,
    AXT_STATUS_VOICE_ENABLED = 1u << 2,
    AXT_STATUS_MAX_OK = 1u << 3,
    AXT_STATUS_IMU_OK = 1u << 4,
    AXT_STATUS_CHARGING = 1u << 5,
    AXT_STATUS_SECURED = 1u << 6,
    AXT_STATUS_MODEL_LOADED = 1u << 7,
};

/* Bits de axt_vitals_packet_t.flags */
enum {
    AXT_VITALS_FINGER = 1u << 0,
    AXT_VITALS_VALID = 1u << 1,
    AXT_VITALS_SATURATED = 1u << 2,
};

/* Comandos de escritura (característica COMMAND). */
enum {
    AXT_CMD_START_MONITORING = 1,
    AXT_CMD_STOP_MONITORING = 2,
    AXT_CMD_CANCEL_ALERT = 3,
    AXT_CMD_CLEAR_EVENTS = 4,
    AXT_CMD_CALIBRATE_IMU = 5,
};

typedef struct {
    uint8_t version_major;
    uint8_t version_minor;
    uint8_t version_patch;
    uint8_t flags;
    uint8_t battery_percent;
    uint16_t battery_mv;
    uint8_t device_state;
    uint8_t quality;
    uint32_t uptime_s;
    uint32_t fall_count;
} axt_status_packet_t;

typedef struct {
    uint16_t bpm;
    uint8_t spo2;
    uint8_t quality;
    uint8_t flags;
    uint8_t reserved;
    uint32_t epoch_s;
} axt_vitals_packet_t;

typedef struct {
    uint8_t type;          /* axt_event_type_t */
    uint8_t flags;         /* bit0 = confirmado por el usuario */
    uint32_t id;
    uint32_t epoch_s;
    uint16_t confidence;   /* 0..1000 */
    uint16_t peak_mg;
    uint8_t rotation_deg;
    uint8_t reserved;
} axt_event_packet_t;

typedef struct {
    uint8_t brightness;
    uint8_t volume;
    uint8_t flags;         /* bit0 voz, bit1 caídas */
    uint8_t voice_threshold;
    int16_t tz_offset_min;
    uint8_t reserved[10];
} axt_config_packet_t;

void axt_proto_status_encode(const axt_status_packet_t *in, uint8_t out[AXT_PROTO_STATUS_LEN]);
bool axt_proto_status_decode(const uint8_t in[AXT_PROTO_STATUS_LEN], axt_status_packet_t *out);

void axt_proto_vitals_encode(const axt_vitals_packet_t *in, uint8_t out[AXT_PROTO_VITALS_LEN]);
bool axt_proto_vitals_decode(const uint8_t in[AXT_PROTO_VITALS_LEN], axt_vitals_packet_t *out);

void axt_proto_event_encode(const axt_event_packet_t *in, uint8_t out[AXT_PROTO_EVENT_LEN]);
bool axt_proto_event_decode(const uint8_t in[AXT_PROTO_EVENT_LEN], axt_event_packet_t *out);

void axt_proto_config_encode(const axt_config_packet_t *in, uint8_t out[AXT_PROTO_CONFIG_LEN]);
bool axt_proto_config_decode(const uint8_t in[AXT_PROTO_CONFIG_LEN], axt_config_packet_t *out);

void axt_proto_ack_encode(uint32_t event_id, uint8_t out[AXT_PROTO_ACK_LEN]);
bool axt_proto_ack_decode(const uint8_t *in, size_t len, uint32_t *event_id);

void axt_proto_time_encode(uint64_t epoch_ms, uint8_t out[AXT_PROTO_TIME_LEN]);
bool axt_proto_time_decode(const uint8_t *in, size_t len, uint64_t *epoch_ms);

#ifdef __cplusplus
}
#endif
