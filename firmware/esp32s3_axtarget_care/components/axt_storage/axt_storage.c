#include "axt_storage.h"

#include <stdio.h>
#include <string.h>
#include "esp_log.h"
#include "esp_random.h"
#include "esp_spiffs.h"
#include "nvs.h"
#include "nvs_flash.h"

#define NVS_NAMESPACE "axtarget"
#define EVENTS_PATH   "/storage/events.csv"
#define EVENTS_MAX_BYTES (64 * 1024)

static const char *TAG = "axt_storage";
static axt_settings_t s_settings;
static bool s_mounted;

static void generate_token(char *out, size_t len)
{
    static const char hex[] = "0123456789abcdef";
    if (len < 33) {
        out[0] = '\0';
        return;
    }
    for (size_t i = 0; i + 1 < len && i < 48; i += 2) {
        const uint8_t b = (uint8_t)(esp_random() & 0xFF);
        out[i] = hex[b >> 4];
        out[i + 1] = hex[b & 0x0F];
    }
    out[(len - 1 < 48) ? len - 1 : 48] = '\0';
}

void axt_settings_reset_defaults(void)
{
    memset(&s_settings, 0, sizeof(s_settings));
    s_settings.brightness = 70;
    s_settings.volume = 60;
    s_settings.voice_enabled = true;
    s_settings.fall_enabled = true;
    s_settings.voice_threshold = 70;
    s_settings.tz_offset_min = -360;   /* America/Mexico_City por defecto */
    s_settings.fall_count = 0;
    generate_token(s_settings.api_token, sizeof(s_settings.api_token));
}

esp_err_t axt_settings_save(void)
{
    nvs_handle_t h;
    esp_err_t err = nvs_open(NVS_NAMESPACE, NVS_READWRITE, &h);
    if (err != ESP_OK) return err;
    nvs_set_u8(h, "bright", s_settings.brightness);
    nvs_set_u8(h, "volume", s_settings.volume);
    nvs_set_u8(h, "voice_en", s_settings.voice_enabled ? 1 : 0);
    nvs_set_u8(h, "fall_en", s_settings.fall_enabled ? 1 : 0);
    nvs_set_u8(h, "voice_th", s_settings.voice_threshold);
    nvs_set_i16(h, "tz_min", s_settings.tz_offset_min);
    nvs_set_u32(h, "falls", s_settings.fall_count);
    nvs_set_str(h, "wifi_ssid", s_settings.wifi_ssid);
    nvs_set_str(h, "wifi_pass", s_settings.wifi_pass);
    nvs_set_str(h, "api_token", s_settings.api_token);
    err = nvs_commit(h);
    nvs_close(h);
    return err;
}

esp_err_t axt_storage_init(void)
{
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        err = nvs_flash_init();
    }
    if (err != ESP_OK) return err;

    axt_settings_reset_defaults();
    nvs_handle_t h;
    if (nvs_open(NVS_NAMESPACE, NVS_READONLY, &h) == ESP_OK) {
        size_t len = sizeof(s_settings.wifi_ssid);
        if (nvs_get_str(h, "wifi_ssid", s_settings.wifi_ssid, &len) != ESP_OK) s_settings.wifi_ssid[0] = '\0';
        len = sizeof(s_settings.wifi_pass);
        if (nvs_get_str(h, "wifi_pass", s_settings.wifi_pass, &len) != ESP_OK) s_settings.wifi_pass[0] = '\0';
        len = sizeof(s_settings.api_token);
        if (nvs_get_str(h, "api_token", s_settings.api_token, &len) != ESP_OK) s_settings.api_token[0] = '\0';
        nvs_get_u8(h, "bright", &s_settings.brightness);
        nvs_get_u8(h, "volume", &s_settings.volume);
        nvs_get_u8(h, "voice_th", &s_settings.voice_threshold);
        uint8_t flag = 1;
        if (nvs_get_u8(h, "voice_en", &flag) == ESP_OK) s_settings.voice_enabled = flag != 0;
        flag = 1;
        if (nvs_get_u8(h, "fall_en", &flag) == ESP_OK) s_settings.fall_enabled = flag != 0;
        nvs_get_i16(h, "tz_min", &s_settings.tz_offset_min);
        nvs_get_u32(h, "falls", &s_settings.fall_count);
        nvs_close(h);
    }
    if (s_settings.api_token[0] == '\0') {
        generate_token(s_settings.api_token, sizeof(s_settings.api_token));
        axt_settings_save();
        ESP_LOGI(TAG, "Token del API local generado (visible por BLE y en pantalla)");
    }

    esp_vfs_spiffs_conf_t conf = {
        .base_path = "/storage",
        .partition_label = "storage",
        .max_files = 4,
        .format_if_mount_failed = true,
    };
    err = esp_vfs_spiffs_register(&conf);
    s_mounted = (err == ESP_OK);
    if (!s_mounted) {
        ESP_LOGW(TAG, "SPIFFS no disponible (%s); los eventos quedarán solo en RAM", esp_err_to_name(err));
    } else {
        size_t total = 0, used = 0;
        esp_spiffs_info("storage", &total, &used);
        ESP_LOGI(TAG, "Registro en SPIFFS: %u/%u bytes usados", (unsigned)used, (unsigned)total);
    }
    return ESP_OK;
}

axt_settings_t *axt_settings(void) { return &s_settings; }

esp_err_t axt_storage_append_event(const char *line)
{
    if (!s_mounted || line == NULL) return ESP_ERR_INVALID_STATE;
    FILE *f = fopen(EVENTS_PATH, "a");
    if (f == NULL) return ESP_FAIL;
    fprintf(f, "%s\n", line);
    fclose(f);
    return ESP_OK;
}

int axt_storage_load_events(char lines[][128], int max)
{
    if (!s_mounted || max <= 0) return 0;
    FILE *f = fopen(EVENTS_PATH, "r");
    if (f == NULL) return 0;

    /* Lee todo y conserva las últimas `max` líneas. */
    static char ring[64][128];
    const int cap = (max > 64) ? 64 : max;
    int count = 0;
    char buffer[128];
    while (fgets(buffer, sizeof(buffer), f) != NULL) {
        size_t len = strlen(buffer);
        while (len > 0 && (buffer[len - 1] == '\n' || buffer[len - 1] == '\r')) buffer[--len] = '\0';
        if (len == 0) continue;
        strncpy(ring[count % cap], buffer, sizeof(ring[0]) - 1);
        ring[count % cap][sizeof(ring[0]) - 1] = '\0';
        count++;
    }
    fclose(f);

    const int total = (count < cap) ? count : cap;
    for (int i = 0; i < total; i++) {
        const int src = (count - total + i) % cap;
        strncpy(lines[i], ring[src], 127);
        lines[i][127] = '\0';
    }
    return total;
}

esp_err_t axt_storage_rewrite_events(char lines[][128], int count)
{
    if (!s_mounted) return ESP_ERR_INVALID_STATE;
    FILE *f = fopen(EVENTS_PATH, "w");
    if (f == NULL) return ESP_FAIL;
    for (int i = 0; i < count; i++) fprintf(f, "%s\n", lines[i]);
    fclose(f);
    return ESP_OK;
}
