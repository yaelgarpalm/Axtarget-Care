#include "axt_ble_proto.h"

#include <string.h>

static void put_u16(uint8_t *p, uint16_t v)
{
    p[0] = (uint8_t)(v & 0xFF);
    p[1] = (uint8_t)(v >> 8);
}

static uint16_t get_u16(const uint8_t *p)
{
    return (uint16_t)(p[0] | ((uint16_t)p[1] << 8));
}

static void put_u32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)(v & 0xFF);
    p[1] = (uint8_t)((v >> 8) & 0xFF);
    p[2] = (uint8_t)((v >> 16) & 0xFF);
    p[3] = (uint8_t)((v >> 24) & 0xFF);
}

static uint32_t get_u32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

void axt_proto_status_encode(const axt_status_packet_t *in, uint8_t out[AXT_PROTO_STATUS_LEN])
{
    memset(out, 0, AXT_PROTO_STATUS_LEN);
    if (in == NULL) return;
    out[0] = in->version_major;
    out[1] = in->version_minor;
    out[2] = in->version_patch;
    out[3] = in->flags;
    out[4] = in->battery_percent;
    put_u16(&out[5], in->battery_mv);
    out[7] = in->device_state;
    out[8] = in->quality;
    put_u32(&out[9], in->uptime_s);
    put_u32(&out[13], in->fall_count);
    /* out[17..19] reservados */
}

bool axt_proto_status_decode(const uint8_t in[AXT_PROTO_STATUS_LEN], axt_status_packet_t *out)
{
    if (in == NULL || out == NULL) return false;
    out->version_major = in[0];
    out->version_minor = in[1];
    out->version_patch = in[2];
    out->flags = in[3];
    out->battery_percent = in[4];
    out->battery_mv = get_u16(&in[5]);
    out->device_state = in[7];
    out->quality = in[8];
    out->uptime_s = get_u32(&in[9]);
    out->fall_count = get_u32(&in[13]);
    return true;
}

void axt_proto_vitals_encode(const axt_vitals_packet_t *in, uint8_t out[AXT_PROTO_VITALS_LEN])
{
    memset(out, 0, AXT_PROTO_VITALS_LEN);
    if (in == NULL) return;
    put_u16(&out[0], in->bpm);
    out[2] = in->spo2;
    out[3] = in->quality;
    out[4] = in->flags;
    out[5] = in->reserved;
    put_u32(&out[6], in->epoch_s);
}

bool axt_proto_vitals_decode(const uint8_t in[AXT_PROTO_VITALS_LEN], axt_vitals_packet_t *out)
{
    if (in == NULL || out == NULL) return false;
    out->bpm = get_u16(&in[0]);
    out->spo2 = in[2];
    out->quality = in[3];
    out->flags = in[4];
    out->reserved = in[5];
    out->epoch_s = get_u32(&in[6]);
    return true;
}

void axt_proto_event_encode(const axt_event_packet_t *in, uint8_t out[AXT_PROTO_EVENT_LEN])
{
    memset(out, 0, AXT_PROTO_EVENT_LEN);
    if (in == NULL) return;
    out[0] = in->type;
    out[1] = in->flags;
    put_u32(&out[2], in->id);
    put_u32(&out[6], in->epoch_s);
    put_u16(&out[10], in->confidence);
    put_u16(&out[12], in->peak_mg);
    out[14] = in->rotation_deg;
    out[15] = in->reserved;
}

bool axt_proto_event_decode(const uint8_t in[AXT_PROTO_EVENT_LEN], axt_event_packet_t *out)
{
    if (in == NULL || out == NULL) return false;
    out->type = in[0];
    out->flags = in[1];
    out->id = get_u32(&in[2]);
    out->epoch_s = get_u32(&in[6]);
    out->confidence = get_u16(&in[10]);
    out->peak_mg = get_u16(&in[12]);
    out->rotation_deg = in[14];
    out->reserved = in[15];
    return true;
}

void axt_proto_config_encode(const axt_config_packet_t *in, uint8_t out[AXT_PROTO_CONFIG_LEN])
{
    memset(out, 0, AXT_PROTO_CONFIG_LEN);
    if (in == NULL) return;
    out[0] = in->brightness;
    out[1] = in->volume;
    out[2] = in->flags;
    out[3] = in->voice_threshold;
    put_u16(&out[4], (uint16_t)in->tz_offset_min);
    memcpy(&out[6], in->reserved, sizeof(in->reserved));
}

bool axt_proto_config_decode(const uint8_t in[AXT_PROTO_CONFIG_LEN], axt_config_packet_t *out)
{
    if (in == NULL || out == NULL) return false;
    out->brightness = in[0] > 100 ? 100 : in[0];
    out->volume = in[1] > 100 ? 100 : in[1];
    out->flags = in[2];
    out->voice_threshold = in[3] > 100 ? 100 : in[3];
    out->tz_offset_min = (int16_t)get_u16(&in[4]);
    memcpy(out->reserved, &in[6], sizeof(out->reserved));
    return true;
}

void axt_proto_ack_encode(uint32_t event_id, uint8_t out[AXT_PROTO_ACK_LEN])
{
    put_u32(out, event_id);
}

bool axt_proto_ack_decode(const uint8_t *in, size_t len, uint32_t *event_id)
{
    if (in == NULL || event_id == NULL || len < AXT_PROTO_ACK_LEN) return false;
    *event_id = get_u32(in);
    return true;
}

void axt_proto_time_encode(uint64_t epoch_ms, uint8_t out[AXT_PROTO_TIME_LEN])
{
    put_u32(&out[0], (uint32_t)(epoch_ms & 0xFFFFFFFFu));
    put_u32(&out[4], (uint32_t)(epoch_ms >> 32));
}

bool axt_proto_time_decode(const uint8_t *in, size_t len, uint64_t *epoch_ms)
{
    if (in == NULL || epoch_ms == NULL || len < AXT_PROTO_TIME_LEN) return false;
    *epoch_ms = (uint64_t)get_u32(&in[0]) | ((uint64_t)get_u32(&in[4]) << 32);
    return true;
}
