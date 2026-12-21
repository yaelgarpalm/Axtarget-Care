/*
 * Pruebas de escritorio del protocolo BLE extendido: ida y vuelta de cada
 * paquete y comprobación del orden little-endian que espera la app.
 */
#include <stdio.h>
#include <string.h>

#include "axt_ble_proto.h"

static int g_checks;
static int g_fails;

#define CHECK(cond, msg)                                   \
    do {                                                   \
        g_checks++;                                        \
        if (!(cond)) {                                     \
            g_fails++;                                     \
            printf("  FALLO: %s (%d)\n", msg, __LINE__);   \
        }                                                  \
    } while (0)

static void test_status(void)
{
    const axt_status_packet_t in = {
        .version_major = 1, .version_minor = 0, .version_patch = 0,
        .flags = AXT_STATUS_MONITORING | AXT_STATUS_SECURED,
        .battery_percent = 87, .battery_mv = 3980, .device_state = AXT_STATE_MONITORING,
        .quality = 92, .uptime_s = 3600, .fall_count = 3,
    };
    uint8_t out[AXT_PROTO_STATUS_LEN];
    axt_proto_status_encode(&in, out);
    CHECK(out[0] == 1 && out[3] == (AXT_STATUS_MONITORING | AXT_STATUS_SECURED), "cabecera de estado");
    CHECK(out[4] == 87 && out[5] == (uint8_t)(3980 & 0xFF) && out[6] == (uint8_t)(3980 >> 8),
          "batería little-endian");
    CHECK(out[19] == 0, "contador de caídas LE");

    axt_status_packet_t back;
    CHECK(axt_proto_status_decode(out, &back), "decodifica estado");
    CHECK(back.battery_mv == 3980 && back.uptime_s == 3600 && back.fall_count == 3 &&
              back.device_state == AXT_STATE_MONITORING,
          "estado ida y vuelta");
}

static void test_vitals(void)
{
    const axt_vitals_packet_t in = {.bpm = 72, .spo2 = 97, .quality = 80,
                                    .flags = AXT_VITALS_FINGER | AXT_VITALS_VALID,
                                    .epoch_s = 1730000000u};
    uint8_t out[AXT_PROTO_VITALS_LEN];
    axt_proto_vitals_encode(&in, out);
    CHECK(out[0] == 72 && out[1] == 0, "pulso LE");
    CHECK(out[2] == 97 && out[3] == 80, "SpO₂ y calidad");
    axt_vitals_packet_t back;
    CHECK(axt_proto_vitals_decode(out, &back), "decodifica vitales");
    CHECK(back.bpm == 72 && back.spo2 == 97 && back.epoch_s == 1730000000u, "vitales ida y vuelta");
}

static void test_event(void)
{
    const axt_event_packet_t in = {.type = 2, .flags = 0, .id = 0x01020304, .epoch_s = 1730000123u,
                                   .confidence = 912, .peak_mg = 2450, .rotation_deg = 74};
    uint8_t out[AXT_PROTO_EVENT_LEN];
    axt_proto_event_encode(&in, out);
    CHECK(out[2] == 0x04 && out[5] == 0x01, "id LE");
    axt_event_packet_t back;
    CHECK(axt_proto_event_decode(out, &back), "decodifica evento");
    CHECK(back.id == 0x01020304 && back.confidence == 912 && back.peak_mg == 2450 &&
              back.rotation_deg == 74 && back.epoch_s == 1730000123u,
          "evento ida y vuelta");
}

static void test_config(void)
{
    const axt_config_packet_t in = {.brightness = 70, .volume = 55, .flags = 0x03,
                                    .voice_threshold = 80, .tz_offset_min = -360};
    uint8_t out[AXT_PROTO_CONFIG_LEN];
    axt_proto_config_encode(&in, out);
    CHECK(out[0] == 70 && out[1] == 55 && out[2] == 3, "config básica");
    CHECK(out[4] == (uint8_t)(-360 & 0xFF) && out[5] == (uint8_t)((-360 >> 8) & 0xFF), "zona horaria LE");
    axt_config_packet_t back;
    CHECK(axt_proto_config_decode(out, &back), "decodifica config");
    CHECK(back.voice_threshold == 80 && back.tz_offset_min == -360, "config ida y vuelta");
}

static void test_ack_time(void)
{
    uint8_t ack[AXT_PROTO_ACK_LEN];
    axt_proto_ack_encode(0xDEADBEEF, ack);
    uint32_t id = 0;
    CHECK(axt_proto_ack_decode(ack, sizeof(ack), &id) && id == 0xDEADBEEF, "acuse ida y vuelta");
    CHECK(!axt_proto_ack_decode(ack, 2, &id), "acuse corto rechazado");

    uint8_t t[AXT_PROTO_TIME_LEN];
    axt_proto_time_encode(1730000000123ull, t);
    uint64_t ms = 0;
    CHECK(axt_proto_time_decode(t, sizeof(t), &ms) && ms == 1730000000123ull, "hora ida y vuelta");
}

int main(void)
{
    printf("== test_ble_proto\n");
    test_status();
    test_vitals();
    test_event();
    test_config();
    test_ack_time();
    printf("  %d comprobaciones, %d fallos\n", g_checks, g_fails);
    return g_fails == 0 ? 0 : 1;
}
