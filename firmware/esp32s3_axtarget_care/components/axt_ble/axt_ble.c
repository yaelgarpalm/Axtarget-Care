/*
 * Implementación BLE con NimBLE.
 *
 * UUID heredados (idénticos al UNO Q):
 *   6b9f0001-… servicio · 6b9f0002 pulso u16 · 6b9f0003 SpO₂ u8 · 6b9f0004 caídas u32
 *
 * UUID extendidos (nuevos):
 *   6b9f0010-… servicio · 0011 estado · 0012 vitales · 0013 eventos ·
 *   0014 acuse · 0015 configuración · 0016 hora · 0017 comandos ·
 *   0018 información · 0019 red
 */
#include "axt_ble.h"

#include <string.h>
#include "esp_log.h"
#include "host/ble_hs.h"
#include "host/util/util.h"
#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"
#include "services/gap/ble_svc_gap.h"
#include "services/gatt/ble_svc_gatt.h"

#define DEVICE_NAME "axtarget watch"

static const char *TAG = "axt_ble";

/* UUIDs en orden little-endian para BLE_UUID128_INIT. */
static const ble_uuid128_t UUID_LEGACY_SVC = BLE_UUID128_INIT(
    0x61, 0x64, 0x6e, 0x69, 0x5a, 0x54, 0x1d, 0xa1, 0x72, 0x4f, 0x2a, 0x6e, 0x01, 0x00, 0x9f, 0x6b);
static const ble_uuid128_t UUID_LEGACY_BPM = BLE_UUID128_INIT(
    0x61, 0x64, 0x6e, 0x69, 0x5a, 0x54, 0x1d, 0xa1, 0x72, 0x4f, 0x2a, 0x6e, 0x02, 0x00, 0x9f, 0x6b);
static const ble_uuid128_t UUID_LEGACY_SPO2 = BLE_UUID128_INIT(
    0x61, 0x64, 0x6e, 0x69, 0x5a, 0x54, 0x1d, 0xa1, 0x72, 0x4f, 0x2a, 0x6e, 0x03, 0x00, 0x9f, 0x6b);
static const ble_uuid128_t UUID_LEGACY_FALLS = BLE_UUID128_INIT(
    0x61, 0x64, 0x6e, 0x69, 0x5a, 0x54, 0x1d, 0xa1, 0x72, 0x4f, 0x2a, 0x6e, 0x04, 0x00, 0x9f, 0x6b);

static const ble_uuid128_t UUID_EXT_SVC = BLE_UUID128_INIT(
    0x61, 0x64, 0x6e, 0x69, 0x5a, 0x54, 0x1d, 0xa1, 0x72, 0x4f, 0x2a, 0x6e, 0x10, 0x00, 0x9f, 0x6b);
static const ble_uuid128_t UUID_EXT_STATUS = BLE_UUID128_INIT(
    0x61, 0x64, 0x6e, 0x69, 0x5a, 0x54, 0x1d, 0xa1, 0x72, 0x4f, 0x2a, 0x6e, 0x11, 0x00, 0x9f, 0x6b);
static const ble_uuid128_t UUID_EXT_VITALS = BLE_UUID128_INIT(
    0x61, 0x64, 0x6e, 0x69, 0x5a, 0x54, 0x1d, 0xa1, 0x72, 0x4f, 0x2a, 0x6e, 0x12, 0x00, 0x9f, 0x6b);
static const ble_uuid128_t UUID_EXT_EVENTS = BLE_UUID128_INIT(
    0x61, 0x64, 0x6e, 0x69, 0x5a, 0x54, 0x1d, 0xa1, 0x72, 0x4f, 0x2a, 0x6e, 0x13, 0x00, 0x9f, 0x6b);
static const ble_uuid128_t UUID_EXT_ACK = BLE_UUID128_INIT(
    0x61, 0x64, 0x6e, 0x69, 0x5a, 0x54, 0x1d, 0xa1, 0x72, 0x4f, 0x2a, 0x6e, 0x14, 0x00, 0x9f, 0x6b);
static const ble_uuid128_t UUID_EXT_CONFIG = BLE_UUID128_INIT(
    0x61, 0x64, 0x6e, 0x69, 0x5a, 0x54, 0x1d, 0xa1, 0x72, 0x4f, 0x2a, 0x6e, 0x15, 0x00, 0x9f, 0x6b);
static const ble_uuid128_t UUID_EXT_TIME = BLE_UUID128_INIT(
    0x61, 0x64, 0x6e, 0x69, 0x5a, 0x54, 0x1d, 0xa1, 0x72, 0x4f, 0x2a, 0x6e, 0x16, 0x00, 0x9f, 0x6b);
static const ble_uuid128_t UUID_EXT_COMMAND = BLE_UUID128_INIT(
    0x61, 0x64, 0x6e, 0x69, 0x5a, 0x54, 0x1d, 0xa1, 0x72, 0x4f, 0x2a, 0x6e, 0x17, 0x00, 0x9f, 0x6b);
static const ble_uuid128_t UUID_EXT_INFO = BLE_UUID128_INIT(
    0x61, 0x64, 0x6e, 0x69, 0x5a, 0x54, 0x1d, 0xa1, 0x72, 0x4f, 0x2a, 0x6e, 0x18, 0x00, 0x9f, 0x6b);
static const ble_uuid128_t UUID_EXT_NET = BLE_UUID128_INIT(
    0x61, 0x64, 0x6e, 0x69, 0x5a, 0x54, 0x1d, 0xa1, 0x72, 0x4f, 0x2a, 0x6e, 0x19, 0x00, 0x9f, 0x6b);

static uint16_t s_bpm_handle;
static uint16_t s_spo2_handle;
static uint16_t s_falls_handle;
static uint16_t s_status_handle;
static uint16_t s_vitals_handle;
static uint16_t s_events_handle;
static uint16_t s_ack_handle;
static uint16_t s_config_handle;
static uint16_t s_time_handle;
static uint16_t s_command_handle;
static uint16_t s_info_handle;
static uint16_t s_net_handle;

static uint16_t s_conn = BLE_HS_CONN_HANDLE_NONE;
static bool s_secured;
static axt_ble_callbacks_t s_cb;
static char s_net_info[220] = "ip=0.0.0.0;https=off";
static char s_info[160] = "AxTarget Care ESP32-S3-Touch-LCD-1.46";

/* Últimos valores heredados (los que espera la app actual). */
static uint16_t s_bpm_value;
static uint8_t s_spo2_value;
static uint32_t s_falls_value;

/* Configuración publicada por lectura. */
static axt_config_packet_t s_config_value;
static axt_status_packet_t s_status_value;
static axt_vitals_packet_t s_vitals_value;

static int gatt_access(uint16_t conn_handle, uint16_t attr_handle, struct ble_gatt_access_ctxt *ctxt,
                       void *arg);

/* Almacén de claves de emparejamiento (NVS). Sin esta inicialización el
 * emparejamiento con el teléfono no puede guardar claves y se queda colgado. */
void ble_store_config_init(void);

static struct ble_gatt_chr_def legacy_chars[] = {
    {.uuid = &UUID_LEGACY_BPM.u, .access_cb = gatt_access, .arg = (void *)1, .flags = BLE_GATT_CHR_F_READ | BLE_GATT_CHR_F_NOTIFY, .val_handle = &s_bpm_handle},
    {.uuid = &UUID_LEGACY_SPO2.u, .access_cb = gatt_access, .arg = (void *)2, .flags = BLE_GATT_CHR_F_READ | BLE_GATT_CHR_F_NOTIFY, .val_handle = &s_spo2_handle},
    {.uuid = &UUID_LEGACY_FALLS.u, .access_cb = gatt_access, .arg = (void *)3, .flags = BLE_GATT_CHR_F_READ | BLE_GATT_CHR_F_NOTIFY, .val_handle = &s_falls_handle},
    {0},
};

static struct ble_gatt_chr_def ext_chars[] = {
    {.uuid = &UUID_EXT_STATUS.u, .access_cb = gatt_access, .arg = (void *)10, .flags = BLE_GATT_CHR_F_READ | BLE_GATT_CHR_F_NOTIFY, .val_handle = &s_status_handle},
    {.uuid = &UUID_EXT_VITALS.u, .access_cb = gatt_access, .arg = (void *)11, .flags = BLE_GATT_CHR_F_READ | BLE_GATT_CHR_F_NOTIFY, .val_handle = &s_vitals_handle},
    /* Solo notify: no hay lectura del último evento (no se guarda su paquete). */
    {.uuid = &UUID_EXT_EVENTS.u, .access_cb = gatt_access, .arg = (void *)12, .flags = BLE_GATT_CHR_F_NOTIFY, .val_handle = &s_events_handle},
    {.uuid = &UUID_EXT_ACK.u, .access_cb = gatt_access, .arg = (void *)13, .flags = BLE_GATT_CHR_F_WRITE | BLE_GATT_CHR_F_WRITE_ENC, .val_handle = &s_ack_handle},
    {.uuid = &UUID_EXT_CONFIG.u, .access_cb = gatt_access, .arg = (void *)14, .flags = BLE_GATT_CHR_F_READ | BLE_GATT_CHR_F_WRITE | BLE_GATT_CHR_F_WRITE_ENC, .val_handle = &s_config_handle},
    {.uuid = &UUID_EXT_TIME.u, .access_cb = gatt_access, .arg = (void *)15, .flags = BLE_GATT_CHR_F_WRITE | BLE_GATT_CHR_F_WRITE_ENC, .val_handle = &s_time_handle},
    {.uuid = &UUID_EXT_COMMAND.u, .access_cb = gatt_access, .arg = (void *)16, .flags = BLE_GATT_CHR_F_WRITE | BLE_GATT_CHR_F_WRITE_ENC, .val_handle = &s_command_handle},
    {.uuid = &UUID_EXT_INFO.u, .access_cb = gatt_access, .arg = (void *)17, .flags = BLE_GATT_CHR_F_READ | BLE_GATT_CHR_F_READ_ENC, .val_handle = &s_info_handle},
    {.uuid = &UUID_EXT_NET.u, .access_cb = gatt_access, .arg = (void *)18, .flags = BLE_GATT_CHR_F_READ | BLE_GATT_CHR_F_READ_ENC | BLE_GATT_CHR_F_WRITE | BLE_GATT_CHR_F_WRITE_ENC, .val_handle = &s_net_handle},
    {0},
};

static const struct ble_gatt_svc_def gatt_services[] = {
    {
        .type = BLE_GATT_SVC_TYPE_PRIMARY,
        .uuid = &UUID_LEGACY_SVC.u,
        .characteristics = legacy_chars,
    },
    {
        .type = BLE_GATT_SVC_TYPE_PRIMARY,
        .uuid = &UUID_EXT_SVC.u,
        .characteristics = ext_chars,
    },
    {0},
};

static int read_blob(struct ble_gatt_access_ctxt *ctxt, const uint8_t *data, uint16_t len)
{
    return os_mbuf_append(ctxt->om, data, len) == 0 ? 0 : BLE_ATT_ERR_INSUFFICIENT_RES;
}

static int gatt_access(uint16_t conn_handle, uint16_t attr_handle, struct ble_gatt_access_ctxt *ctxt,
                       void *arg)
{
    (void)conn_handle;
    (void)attr_handle;
    const int which = (int)(intptr_t)arg;
    const uint16_t len = OS_MBUF_PKTLEN(ctxt->om);

    if (ctxt->op == BLE_GATT_ACCESS_OP_READ_CHR) {
        switch (which) {
        case 1: {
            uint8_t b[2] = {(uint8_t)(s_bpm_value & 0xFF), (uint8_t)(s_bpm_value >> 8)};
            return read_blob(ctxt, b, sizeof(b));
        }
        case 2: {
            const uint8_t b = s_spo2_value;
            return read_blob(ctxt, &b, 1);
        }
        case 3: {
            uint8_t b[4] = {(uint8_t)(s_falls_value & 0xFF), (uint8_t)((s_falls_value >> 8) & 0xFF),
                            (uint8_t)((s_falls_value >> 16) & 0xFF), (uint8_t)(s_falls_value >> 24)};
            return read_blob(ctxt, b, sizeof(b));
        }
        case 10: {
            uint8_t out[AXT_PROTO_STATUS_LEN];
            axt_proto_status_encode(&s_status_value, out);
            return read_blob(ctxt, out, sizeof(out));
        }
        case 11: {
            uint8_t out[AXT_PROTO_VITALS_LEN];
            axt_proto_vitals_encode(&s_vitals_value, out);
            return read_blob(ctxt, out, sizeof(out));
        }
        case 14: {
            uint8_t out[AXT_PROTO_CONFIG_LEN];
            axt_proto_config_encode(&s_config_value, out);
            return read_blob(ctxt, out, sizeof(out));
        }
        case 17:
            return read_blob(ctxt, (const uint8_t *)s_info, (uint16_t)strlen(s_info));
        case 18:
            return read_blob(ctxt, (const uint8_t *)s_net_info, (uint16_t)strlen(s_net_info));
        default:
            return BLE_ATT_ERR_UNLIKELY;
        }
    }

    /* Escrituras. */
    if (!s_secured) return BLE_ATT_ERR_INSUFFICIENT_ENC;

    uint8_t buf[256] = {0};
    if (len > sizeof(buf)) return BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN;
    if (os_mbuf_copydata(ctxt->om, 0, len, buf) != 0) return BLE_ATT_ERR_UNLIKELY;

    switch (which) {
    case 13: {
        uint32_t id = 0;
        if (!axt_proto_ack_decode(buf, len, &id)) return BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN;
        if (s_cb.on_ack) s_cb.on_ack(id);
        return 0;
    }
    case 14: {
        axt_config_packet_t cfg;
        if (len < AXT_PROTO_CONFIG_LEN || !axt_proto_config_decode(buf, &cfg)) {
            return BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN;
        }
        s_config_value = cfg;
        if (s_cb.on_config) s_cb.on_config(&cfg);
        return 0;
    }
    case 15: {
        uint64_t ms = 0;
        if (!axt_proto_time_decode(buf, len, &ms)) return BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN;
        if (s_cb.on_time) s_cb.on_time((int64_t)(ms / 1000));
        return 0;
    }
    case 16:
        if (len < 1) return BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN;
        if (s_cb.on_command) s_cb.on_command(buf[0]);
        return 0;
    case 18: {
        /* Formato: "ssid\ncontraseña" */
        char text[130] = {0};
        const uint16_t n = (len < sizeof(text) - 1) ? len : (uint16_t)(sizeof(text) - 1);
        memcpy(text, buf, n);
        char *sep = strchr(text, '\n');
        if (sep == NULL) return BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN;
        *sep = '\0';
        if (s_cb.on_net_credentials) s_cb.on_net_credentials(text, sep + 1);
        return 0;
    }
    default:
        return BLE_ATT_ERR_UNLIKELY;
    }
}

static void advertise(void);

static int gap_event(struct ble_gap_event *event, void *arg)
{
    (void)arg;
    switch (event->type) {
    case BLE_GAP_EVENT_CONNECT:
        if (event->connect.status == 0) {
            s_conn = event->connect.conn_handle;
            s_secured = false;
            ESP_LOGI(TAG, "Teléfono conectado (handle %d)", s_conn);
            int rc = ble_gap_security_initiate(s_conn);
            if (rc != 0) ESP_LOGW(TAG, "security_initiate: %d", rc);
        } else {
            advertise();
        }
        return 0;

    case BLE_GAP_EVENT_REPEAT_PAIRING: {
        /* El teléfono intenta emparejar de nuevo con un vínculo anterior:
         * se descarta el vínculo viejo y se continúa con el nuevo. */
        struct ble_gap_conn_desc desc;
        if (ble_gap_conn_find(event->repeat_pairing.conn_handle, &desc) == 0) {
            ble_store_util_delete_peer(&desc.peer_id_addr);
        }
        return BLE_GAP_REPEAT_PAIRING_RETRY;
    }

    case BLE_GAP_EVENT_DISCONNECT:
        ESP_LOGI(TAG, "Desconectado (motivo 0x%02X)", event->disconnect.reason);
        s_conn = BLE_HS_CONN_HANDLE_NONE;
        s_secured = false;
        advertise();
        return 0;

    case BLE_GAP_EVENT_ENC_CHANGE:
        s_secured = (event->enc_change.status == 0);
        if (s_secured) ESP_LOGI(TAG, "Enlace cifrado: sí");
        else ESP_LOGW(TAG, "Enlace cifrado: no (status 0x%02X)", event->enc_change.status);
        return 0;

    case BLE_GAP_EVENT_ADV_COMPLETE:
        advertise();
        return 0;

    default:
        return 0;
    }
}

static void advertise(void)
{
    /* El nombre va en el paquete de anuncio principal para que el teléfono lo
     * muestre al instante (lista de Bluetooth y escaneo de la app). El UUID
     * heredado va en la respuesta de escaneo: ambos no caben juntos en 31 B. */
    struct ble_hs_adv_fields fields = {0};
    fields.flags = BLE_HS_ADV_F_DISC_GEN | BLE_HS_ADV_F_BREDR_UNSUP;
    fields.name = (const uint8_t *)DEVICE_NAME;
    fields.name_len = (uint8_t)strlen(DEVICE_NAME);
    fields.name_is_complete = 1;
    int rc = ble_gap_adv_set_fields(&fields);
    if (rc != 0) ESP_LOGW(TAG, "adv_set_fields: %d", rc);

    struct ble_hs_adv_fields rsp = {0};
    rsp.uuids128 = &UUID_LEGACY_SVC;
    rsp.num_uuids128 = 1;
    rsp.uuids128_is_complete = 1;
    rc = ble_gap_adv_rsp_set_fields(&rsp);
    if (rc != 0) ESP_LOGW(TAG, "adv_rsp_set_fields: %d", rc);

    struct ble_gap_adv_params params = {0};
    params.conn_mode = BLE_GAP_CONN_MODE_UND;
    params.disc_mode = BLE_GAP_DISC_MODE_GEN;
    rc = ble_gap_adv_start(BLE_OWN_ADDR_PUBLIC, NULL, BLE_HS_FOREVER, &params, gap_event, NULL);
    if (rc != 0 && rc != BLE_HS_EALREADY) ESP_LOGW(TAG, "adv_start: %d", rc);
}

static void on_sync(void)
{
    ble_hs_util_ensure_addr(0);
    advertise();
    ESP_LOGI(TAG, "Anunciando como \"%s\"", DEVICE_NAME);
}

static void on_reset(int reason)
{
    ESP_LOGW(TAG, "Reinicio del host BLE (%d)", reason);
}

static void host_task(void *param)
{
    (void)param;
    nimble_port_run();
    nimble_port_freertos_deinit();
}

esp_err_t axt_ble_init(const axt_ble_callbacks_t *callbacks)
{
    if (callbacks) s_cb = *callbacks;

    esp_err_t err = nimble_port_init();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "nimble_port_init: %s", esp_err_to_name(err));
        return err;
    }

    ble_hs_cfg.sync_cb = on_sync;
    ble_hs_cfg.reset_cb = on_reset;
    ble_hs_cfg.store_status_cb = ble_store_util_status_rr;
    ble_hs_cfg.sm_io_cap = BLE_SM_IO_CAP_NO_IO;
    ble_hs_cfg.sm_bonding = 1;
    ble_hs_cfg.sm_mitm = 0;
    ble_hs_cfg.sm_sc = 1;
    ble_hs_cfg.sm_our_key_dist = BLE_SM_PAIR_KEY_DIST_ENC | BLE_SM_PAIR_KEY_DIST_ID;
    ble_hs_cfg.sm_their_key_dist = BLE_SM_PAIR_KEY_DIST_ENC | BLE_SM_PAIR_KEY_DIST_ID;

    ble_svc_gap_init();
    ble_svc_gatt_init();

    int rc = ble_gatts_count_cfg(gatt_services);
    if (rc != 0) return ESP_FAIL;
    rc = ble_gatts_add_svcs(gatt_services);
    if (rc != 0) return ESP_FAIL;
    ble_svc_gap_device_name_set(DEVICE_NAME);
    ble_store_config_init();

    nimble_port_freertos_init(host_task);
    return ESP_OK;
}

bool axt_ble_connected(void) { return s_conn != BLE_HS_CONN_HANDLE_NONE; }
bool axt_ble_secured(void) { return s_secured; }

static void notify(uint16_t handle, const uint8_t *data, uint16_t len)
{
    if (s_conn == BLE_HS_CONN_HANDLE_NONE || handle == 0) return;
    struct os_mbuf *om = ble_hs_mbuf_from_flat(data, len);
    if (om == NULL) return;
    ble_gatts_notify_custom(s_conn, handle, om);
}

void axt_ble_notify_status(const axt_status_packet_t *status)
{
    if (status == NULL) return;
    s_status_value = *status;
    uint8_t out[AXT_PROTO_STATUS_LEN];
    axt_proto_status_encode(status, out);
    notify(s_status_handle, out, sizeof(out));
}

void axt_ble_notify_vitals(const axt_vitals_packet_t *vitals)
{
    if (vitals == NULL) return;
    s_vitals_value = *vitals;
    s_bpm_value = vitals->bpm;
    s_spo2_value = vitals->spo2;
    uint8_t out[AXT_PROTO_VITALS_LEN];
    axt_proto_vitals_encode(vitals, out);
    notify(s_vitals_handle, out, sizeof(out));
    /* Compatibilidad: también se actualizan las características heredadas. */
    uint8_t bpm[2] = {(uint8_t)(s_bpm_value & 0xFF), (uint8_t)(s_bpm_value >> 8)};
    notify(s_bpm_handle, bpm, sizeof(bpm));
    notify(s_spo2_handle, &s_spo2_value, 1);
}

void axt_ble_notify_event(const axt_event_packet_t *event)
{
    if (event == NULL) return;
    uint8_t out[AXT_PROTO_EVENT_LEN];
    axt_proto_event_encode(event, out);
    notify(s_events_handle, out, sizeof(out));
}

void axt_ble_set_fall_count(uint32_t count)
{
    s_falls_value = count;
    uint8_t b[4] = {(uint8_t)(count & 0xFF), (uint8_t)((count >> 8) & 0xFF),
                    (uint8_t)((count >> 16) & 0xFF), (uint8_t)(count >> 24)};
    notify(s_falls_handle, b, sizeof(b));
}

void axt_ble_set_net_info(const char *info)
{
    if (info == NULL) return;
    strncpy(s_net_info, info, sizeof(s_net_info) - 1);
    s_net_info[sizeof(s_net_info) - 1] = '\0';
}

void axt_ble_set_config(const axt_config_packet_t *config)
{
    if (config) s_config_value = *config;
}
