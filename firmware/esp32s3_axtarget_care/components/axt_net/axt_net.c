/*
 * Wi-Fi y servidor HTTPS local.
 *
 * El dispositivo replica la API del UNO Q (mismas rutas y mismo formato de
 * lectura) para que GuardianMonitorService siga funcionando con su sondeo cada
 * 5 s y su fijación de huella SHA-256.
 */
#include "axt_net.h"

#include <stdio.h>
#include <string.h>
#include "axt_ble.h"
#include "axt_board.h"
#include "axt_events.h"
#include "axt_max30102.h"
#include "axt_storage.h"
#include "axt_voice.h"
#include "esp_event.h"
#include "esp_https_server.h"
#include "esp_log.h"
#include "esp_mac.h"
#include "esp_netif.h"
#include "esp_random.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "mdns.h"
#include "mbedtls/base64.h"
#include "mbedtls/sha256.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

extern const uint8_t servercert_pem_start[] asm("_binary_servercert_pem_start");
extern const uint8_t servercert_pem_end[] asm("_binary_servercert_pem_end");
extern const uint8_t prkey_pem_start[] asm("_binary_prkey_pem_start");
extern const uint8_t prkey_pem_end[] asm("_binary_prkey_pem_end");

static const char *TAG = "axt_net";

static httpd_handle_t s_server;
static bool s_sta_connected;
static bool s_ap_mode;
static char s_ip[16] = "0.0.0.0";
static char s_fingerprint[65];
static char s_token[65];
static char s_ssid[33];
static char s_password[65];
static uint32_t s_posted;
static esp_timer_handle_t s_retry_timer;

static uint32_t uptime_s(void)
{
    return (uint32_t)(esp_timer_get_time() / 1000000);
}

static void token_generate(void)
{
    uint8_t raw[16];
    esp_fill_random(raw, sizeof(raw));
    for (int i = 0; i < 16; i++) snprintf(s_token + i * 2, 3, "%02x", raw[i]);
    s_token[32] = '\0';
}

static void compute_fingerprint(void)
{
    static uint8_t der[2048];
    static const char begin[] = "-----BEGIN CERTIFICATE-----";
    static const char end[] = "-----END CERTIFICATE-----";
    const char *pem = (const char *)servercert_pem_start;
    const char *b64 = strstr(pem, begin);
    const char *footer = strstr(pem, end);
    if (b64 == NULL || footer == NULL || footer <= b64) {
        ESP_LOGE(TAG, "certificado PEM sin cabecera/base64 válida");
        return;
    }
    b64 += sizeof(begin) - 1;
    while (*b64 == ' ' || *b64 == '\r' || *b64 == '\n') b64++;

    size_t der_len = sizeof(der);
    if (mbedtls_base64_decode(der, sizeof(der), &der_len, (const unsigned char *)b64,
                              (size_t)(footer - b64)) != 0) {
        ESP_LOGE(TAG, "no se pudo decodificar el certificado PEM");
        return;
    }

    uint8_t digest[32];
    mbedtls_sha256(der, der_len, digest, 0);
    for (int i = 0; i < 32; i++) snprintf(s_fingerprint + i * 2, 3, "%02x", digest[i]);
    s_fingerprint[64] = '\0';
}

static bool authorized(httpd_req_t *req)
{
    char header[96];
    if (httpd_req_get_hdr_value_str(req, "Authorization", header, sizeof(header)) != ESP_OK) {
        return false;
    }
    const char *prefix = "Bearer ";
    if (strncmp(header, prefix, strlen(prefix)) != 0) return false;
    const char *given = header + strlen(prefix);
    const size_t n = strlen(s_token);
    if (strlen(given) != n) return false;
    uint8_t diff = 0;
    for (size_t i = 0; i < n; i++) diff |= (uint8_t)(given[i] ^ s_token[i]);
    return diff == 0;
}

static esp_err_t send_json(httpd_req_t *req, const char *status, const char *body)
{
    httpd_resp_set_status(req, status);
    httpd_resp_set_type(req, "application/json; charset=utf-8");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    return httpd_resp_send(req, body, HTTPD_RESP_USE_STRLEN);
}

static esp_err_t deny(httpd_req_t *req)
{
    httpd_resp_set_hdr(req, "WWW-Authenticate", "Bearer realm=\"AxTarget ESP32-S3\"");
    return send_json(req, "401 Unauthorized", "{\"error\":\"unauthorized\"}");
}

static esp_err_t h_health(httpd_req_t *req)
{
    char body[160];
    snprintf(body, sizeof(body),
             "{\"ok\":true,\"service\":\"axtarget-esp32s3\",\"time_ms\":%lld,\"uptime_s\":%u}",
             (long long)axt_time_now() * 1000, (unsigned)uptime_s());
    return send_json(req, "200 OK", body);
}

static esp_err_t h_sensor(httpd_req_t *req)
{
    if (!authorized(req)) return deny(req);

    const axt_max_state_t *m = axt_max_state();
    axt_voice_status_t v;
    axt_voice_get_status(&v);
    const int64_t now = axt_time_now();
    const uint32_t falls = axt_settings()->fall_count;

    char body[640];
    int n = snprintf(
        body, sizeof(body),
        "{\"ok\":true,\"received_at_ms\":%lld,\"captured_at_ms\":%lld,\"reading\":{"
        "\"source\":\"esp32s3\",\"device\":\"esp32s3-axtarget-care\","
        "\"bpm\":%ld,\"spo2\":%ld,\"heart_rate_bpm\":%ld,\"spo2_percent\":%ld,"
        "\"finger\":%s,\"sensor_ok\":%s,\"quality\":%u,"
        "\"caidas\":%u,\"fall_count\":%u,"
        "\"voice\":\"%s\",\"voice_confidence\":%u,\"voice_events\":%u,\"voice_model\":%s,"
        "\"battery\":%u,\"battery_mv\":%d,\"uptime_s\":%u,\"wifi_rssi\":%d,"
        "\"event_type\":\"\",\"captured_at_ms\":%lld}}",
        (long long)now * 1000, (long long)now * 1000, (long)m->bpm, (long)m->spo2, (long)m->bpm,
        (long)m->spo2, m->finger ? "true" : "false", m->ok ? "true" : "false", m->quality, (unsigned)falls,
        (unsigned)falls, axt_voice_class_name(v.cls), (unsigned)v.confidence, (unsigned)v.help_events,
        v.demo_model ? "\"demo\"" : (v.model_loaded ? "\"validado\"" : "\"ninguno\""),
        axt_battery_percent(), (int)(axt_battery_voltage() * 1000.0f), (unsigned)uptime_s(),
        s_sta_connected ? -60 : 0, (long long)now * 1000);
    if (n < 0 || n >= (int)sizeof(body)) {
        return send_json(req, "500 Internal Server Error", "{\"error\":\"json_overflow\"}");
    }
    return send_json(req, "200 OK", body);
}

static esp_err_t h_stats(httpd_req_t *req)
{
    if (!authorized(req)) return deny(req);
    char body[320];
    snprintf(body, sizeof(body),
             "{\"ok\":true,\"readings\":%d,\"latest_received_at_ms\":%lld,\"uptime_s\":%u,"
             "\"events\":%d,\"pending\":%d,\"posted\":%u,\"ap_mode\":%s}",
             axt_events_count(), (long long)axt_time_now() * 1000, (unsigned)uptime_s(),
             axt_events_count(), axt_events_pending(), (unsigned)s_posted, s_ap_mode ? "true" : "false");
    return send_json(req, "200 OK", body);
}

static esp_err_t h_sensor_post(httpd_req_t *req)
{
    if (!authorized(req)) return deny(req);
    char buf[256];
    int len = req->content_len;
    if (len <= 0 || len >= (int)sizeof(buf)) {
        return send_json(req, "400 Bad Request", "{\"error\":\"invalid_payload\"}");
    }
    int got = httpd_req_recv(req, buf, len);
    if (got <= 0) return send_json(req, "400 Bad Request", "{\"error\":\"invalid_payload\"}");
    buf[got] = '\0';

    /* Se aceptan los eventos que la app quiera registrar (tipo y confianza). */
    const char *type = strstr(buf, "\"event_type\"");
    if (type != NULL) {
        char name[24] = {0};
        const char *colon = strchr(type, ':');
        if (colon != NULL) {
            const char *q1 = strchr(colon, '"');
            const char *q2 = q1 ? strchr(q1 + 1, '"') : NULL;
            if (q1 && q2 && (q2 - q1 - 1) < (int)sizeof(name)) {
                memcpy(name, q1 + 1, (size_t)(q2 - q1 - 1));
                if (strstr(name, "fall") != NULL) {
                    axt_events_push(AXT_EVT_SYSTEM, 1000, 0, 0);
                }
            }
        }
    }
    s_posted++;
    char body[128];
    snprintf(body, sizeof(body),
             "{\"ok\":true,\"id\":%lu,\"received_at_ms\":%lld}", (unsigned long)s_posted,
             (long long)axt_time_now() * 1000);
    return send_json(req, "201 Created", body);
}

static esp_err_t h_root(httpd_req_t *req)
{
    static const char page[] =
        "<!doctype html><html lang='es'><meta charset='utf-8'><title>AxTarget Care ESP32-S3</title>"
        "<body><h1>AxTarget Care - ESP32-S3</h1><p>API local en linea: /health, /api/v1/stats y "
        "/api/v1/sensor (Bearer token).</p></body></html>";
    httpd_resp_set_type(req, "text/html; charset=utf-8");
    return httpd_resp_send(req, page, HTTPD_RESP_USE_STRLEN);
}

static esp_err_t start_server(void)
{
    if (s_server != NULL) return ESP_OK;
    httpd_ssl_config_t cfg = HTTPD_SSL_CONFIG_DEFAULT();
    cfg.port_secure = AXT_NET_PORT;
    cfg.servercert = servercert_pem_start;
    cfg.servercert_len = (servercert_pem_end - servercert_pem_start);
    cfg.prvtkey_pem = prkey_pem_start;
    cfg.prvtkey_len = (prkey_pem_end - prkey_pem_start);
    cfg.httpd.max_open_sockets = 3;
    cfg.httpd.lru_purge_enable = true;
    cfg.httpd.recv_wait_timeout = 5;
    cfg.httpd.send_wait_timeout = 5;

    esp_err_t err = httpd_ssl_start(&s_server, &cfg);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "servidor HTTPS: %s", esp_err_to_name(err));
        return err;
    }
    const httpd_uri_t uris[] = {
        {.uri = "/", .method = HTTP_GET, .handler = h_root},
        {.uri = "/health", .method = HTTP_GET, .handler = h_health},
        {.uri = "/api/v1/sensor", .method = HTTP_GET, .handler = h_sensor},
        {.uri = "/api/v1/sensor", .method = HTTP_POST, .handler = h_sensor_post},
        {.uri = "/api/v1/stats", .method = HTTP_GET, .handler = h_stats},
    };
    for (size_t i = 0; i < sizeof(uris) / sizeof(uris[0]); i++) {
        httpd_register_uri_handler(s_server, &uris[i]);
    }
    ESP_LOGI(TAG, "HTTPS en https://%s:%d", s_ip, AXT_NET_PORT);
    return ESP_OK;
}

static void retry_connect(void *arg)
{
    (void)arg;
    if (!s_sta_connected && s_ssid[0] != '\0') {
        ESP_LOGI(TAG, "reintentando Wi-Fi \"%s\"", s_ssid);
        esp_wifi_connect();
    }
}

static void wifi_event(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    (void)arg;
    if (base == WIFI_EVENT && id == WIFI_EVENT_STA_START) {
        esp_wifi_connect();
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
        s_sta_connected = false;
        snprintf(s_ip, sizeof(s_ip), "0.0.0.0");
        if (s_retry_timer) esp_timer_start_once(s_retry_timer, 5 * 1000000);
    } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        const ip_event_got_ip_t *ev = (const ip_event_got_ip_t *)data;
        snprintf(s_ip, sizeof(s_ip), IPSTR, IP2STR(&ev->ip_info.ip));
        s_sta_connected = true;
        ESP_LOGI(TAG, "Wi-Fi conectado: %s", s_ip);
        axt_net_publish_ble_info();
        if (s_server == NULL) start_server();
    }
}

static void start_ap(void)
{
    s_ap_mode = true;
    esp_netif_create_default_wifi_ap();
    wifi_config_t ap = {0};
    memcpy(ap.ap.ssid, "AxTarget-Care", 13);
    ap.ap.ssid_len = strlen("AxTarget-Care");
    ap.ap.channel = 6;
    ap.ap.max_connection = 2;
    ap.ap.authmode = WIFI_AUTH_OPEN;
    esp_wifi_set_mode(WIFI_MODE_AP);
    esp_wifi_set_config(WIFI_IF_AP, &ap);
    esp_wifi_start();
    esp_netif_ip_info_t info;
    esp_netif_t *netif = esp_netif_get_handle_from_ifkey("WIFI_AP_DEF");
    if (netif && esp_netif_get_ip_info(netif, &info) == ESP_OK) {
        snprintf(s_ip, sizeof(s_ip), IPSTR, IP2STR(&info.ip));
    } else {
        snprintf(s_ip, sizeof(s_ip), "192.168.4.1");
    }
    ESP_LOGW(TAG, "Sin credenciales: punto de acceso abierto \"AxTarget-Care\" en %s", s_ip);
    start_server();
    axt_net_publish_ble_info();
}

esp_err_t axt_net_init(void)
{
    compute_fingerprint();
    axt_settings_t *st = axt_settings();
    snprintf(s_ssid, sizeof(s_ssid), "%s", st->wifi_ssid);
    snprintf(s_password, sizeof(s_password), "%s", st->wifi_pass);
    if (st->api_token[0] != '\0') {
        snprintf(s_token, sizeof(s_token), "%s", st->api_token);
    } else {
        token_generate();
        snprintf(st->api_token, sizeof(st->api_token), "%s", s_token);
        axt_settings_save();
    }

    /* Wi-Fi es opcional. No iniciar un AP HTTPS por defecto: consume memoria
     * interna que BLE necesita para emparejamiento y alertas. Las credenciales
     * se pueden provisionar por BLE y se aplican en el siguiente reinicio. */
    if (s_ssid[0] == '\0') {
        s_ap_mode = false;
        s_sta_connected = false;
        s_ip[0] = '\0';
        ESP_LOGI(TAG, "Wi-Fi sin configurar; se mantiene BLE y el monitoreo local. Configura la red por BLE.");
        return ESP_OK;
    }

    esp_err_t err = esp_netif_init();
    if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) {
        ESP_LOGE(TAG, "No se pudo iniciar esp_netif: %s; se conserva BLE y el monitoreo local",
                 esp_err_to_name(err));
        return err;
    }
    err = esp_event_loop_create_default();
    if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) {
        ESP_LOGE(TAG, "No se pudo crear el loop de eventos: %s; se conserva BLE y el monitoreo local",
                 esp_err_to_name(err));
        return err;
    }

    const esp_timer_create_args_t args = {.callback = retry_connect, .name = "wifi_retry"};
    esp_timer_create(&args, &s_retry_timer);

    if (s_ssid[0] == '\0') {
        wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
        err = esp_wifi_init(&cfg);
        if (err != ESP_OK) {
            ESP_LOGE(TAG, "No se pudo iniciar Wi-Fi AP: %s; se conserva BLE y el monitoreo local",
                     esp_err_to_name(err));
            return err;
        }
        err = esp_event_handler_instance_register(WIFI_EVENT, ESP_EVENT_ANY_ID, wifi_event, NULL, NULL);
        if (err != ESP_OK) {
            ESP_LOGE(TAG, "No se pudo registrar el evento Wi-Fi: %s", esp_err_to_name(err));
            esp_wifi_deinit();
            return err;
        }
        start_ap();
    } else {
        esp_netif_create_default_wifi_sta();
        wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
        err = esp_wifi_init(&cfg);
        if (err != ESP_OK) {
            ESP_LOGE(TAG, "No se pudo iniciar Wi-Fi STA: %s; se conserva BLE y el monitoreo local",
                     esp_err_to_name(err));
            return err;
        }
        err = esp_event_handler_instance_register(WIFI_EVENT, ESP_EVENT_ANY_ID, wifi_event, NULL, NULL);
        if (err != ESP_OK) {
            ESP_LOGE(TAG, "No se pudo registrar el evento Wi-Fi: %s", esp_err_to_name(err));
            esp_wifi_deinit();
            return err;
        }
        err = esp_event_handler_instance_register(IP_EVENT, IP_EVENT_STA_GOT_IP, wifi_event, NULL, NULL);
        if (err != ESP_OK) {
            ESP_LOGE(TAG, "No se pudo registrar el evento IP: %s", esp_err_to_name(err));
            esp_event_handler_instance_unregister(WIFI_EVENT, ESP_EVENT_ANY_ID, NULL);
            esp_wifi_deinit();
            return err;
        }
        wifi_config_t sta = {0};
        strncpy((char *)sta.sta.ssid, s_ssid, sizeof(sta.sta.ssid) - 1);
        strncpy((char *)sta.sta.password, s_password, sizeof(sta.sta.password) - 1);
        sta.sta.threshold.authmode = WIFI_AUTH_WPA2_PSK;
        err = esp_wifi_set_mode(WIFI_MODE_STA);
        if (err == ESP_OK) err = esp_wifi_set_config(WIFI_IF_STA, &sta);
        if (err == ESP_OK) err = esp_wifi_start();
        if (err != ESP_OK) {
            ESP_LOGE(TAG, "No se pudo iniciar Wi-Fi STA: %s; se conserva BLE y el monitoreo local",
                     esp_err_to_name(err));
            esp_wifi_deinit();
            return err;
        }
        start_server(); /* disponible en cuanto haya IP */
    }

    if (mdns_init() == ESP_OK) {
        mdns_hostname_set("axtarget-care");
        mdns_instance_name_set("AxTarget Care ESP32-S3");
        mdns_service_add(NULL, "_https", "_tcp", AXT_NET_PORT, NULL, 0);
    }

    ESP_LOGI(TAG, "token de API configurado (%u caracteres), huella %s", (unsigned)strlen(s_token),
             s_fingerprint);
    return ESP_OK;
}

bool axt_net_connected(void) { return s_sta_connected || s_ap_mode; }
const char *axt_net_ip(void) { return s_ip; }
bool axt_net_ap_mode(void) { return s_ap_mode; }
const char *axt_net_fingerprint(void) { return s_fingerprint; }
const char *axt_net_token(void) { return s_token; }
uint32_t axt_net_posted_readings(void) { return s_posted; }

void axt_net_base_url(char *out, size_t len)
{
    if (out == NULL || len == 0) return;
    snprintf(out, len, "https://%s:%d", s_ip, AXT_NET_PORT);
}

esp_err_t axt_net_set_credentials(const char *ssid, const char *password)
{
    if (ssid == NULL || password == NULL || ssid[0] == '\0') return ESP_ERR_INVALID_ARG;
    axt_settings_t *st = axt_settings();
    snprintf(st->wifi_ssid, sizeof(st->wifi_ssid), "%s", ssid);
    snprintf(st->wifi_pass, sizeof(st->wifi_pass), "%s", password);
    axt_settings_save();
    ESP_LOGI(TAG, "credenciales Wi-Fi guardadas; reinicio para aplicarlas");
    return ESP_OK;
}

void axt_net_publish_ble_info(void)
{
    char info[200];
    snprintf(info, sizeof(info), "{\"net\":\"%s\",\"ip\":\"%s\",\"ap\":%s,\"token\":\"%s\"}",
             axt_net_fingerprint(), s_ip, s_ap_mode ? "true" : "false", s_token);
    axt_ble_set_net_info(info);
}
