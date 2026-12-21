#include "axt_events.h"

#include <stdio.h>
#include <string.h>
#include "axt_board.h"
#include "axt_storage.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

static const char *TAG = "axt_events";
static axt_event_t s_events[AXT_EVENTS_MAX];
static int s_count;
static uint32_t s_next_id = 1;
static SemaphoreHandle_t s_lock;

static void persist_all(void)
{
    static char lines[AXT_EVENTS_MAX][128];
    for (int i = 0; i < s_count; i++) {
        snprintf(lines[i], sizeof(lines[i]), "%lu,%u,%lld,%u,%u,%u,%u", (unsigned long)s_events[i].id,
                 s_events[i].type, (long long)s_events[i].epoch_s, s_events[i].confidence,
                 s_events[i].peak_mg, s_events[i].rotation_deg, s_events[i].acked ? 1 : 0);
    }
    axt_storage_rewrite_events(lines, s_count);
}

esp_err_t axt_events_init(void)
{
    if (s_lock == NULL) {
        s_lock = xSemaphoreCreateMutex();
        if (s_lock == NULL) return ESP_ERR_NO_MEM;
    }
    static char lines[64][128];
    const int loaded = axt_storage_load_events(lines, 64);
    s_count = 0;
    uint32_t max_id = 0;
    for (int i = 0; i < loaded; i++) {
        axt_event_t e = {0};
        unsigned long id = 0, type = 0, conf = 0, peak = 0, rot = 0, acked = 0;
        long long epoch = 0;
        if (sscanf(lines[i], "%lu,%lu,%lld,%lu,%lu,%lu,%lu", &id, &type, &epoch, &conf, &peak, &rot,
                   &acked) != 7) {
            continue;
        }
        e.id = (uint32_t)id;
        e.type = (uint8_t)type;
        e.epoch_s = (int64_t)epoch;
        e.confidence = (uint16_t)conf;
        e.peak_mg = (uint16_t)peak;
        e.rotation_deg = (uint8_t)rot;
        e.acked = acked != 0;
        if (e.id > max_id) max_id = e.id;
        /* El índice 0 es el más reciente: se inserta al inicio. */
        if (s_count < AXT_EVENTS_MAX) {
            memmove(&s_events[1], &s_events[0], sizeof(axt_event_t) * (size_t)s_count);
            s_events[0] = e;
            s_count++;
        }
    }
    s_next_id = max_id + 1;
    ESP_LOGI(TAG, "Registro cargado: %d evento(s), próximo id %lu", s_count, (unsigned long)s_next_id);
    return ESP_OK;
}

uint32_t axt_events_push(axt_event_type_t type, uint16_t confidence, uint16_t peak_mg,
                         uint8_t rotation_deg)
{
    if (s_lock) xSemaphoreTake(s_lock, portMAX_DELAY);
    axt_event_t e = {
        .id = s_next_id++,
        .type = (uint8_t)type,
        .flags = 0,
        .epoch_s = axt_time_now(),
        .confidence = confidence,
        .peak_mg = peak_mg,
        .rotation_deg = rotation_deg,
        .acked = false,
    };
    if (s_count < AXT_EVENTS_MAX) {
        memmove(&s_events[1], &s_events[0], sizeof(axt_event_t) * (size_t)s_count);
        s_count++;
    } else {
        memmove(&s_events[1], &s_events[0], sizeof(axt_event_t) * (AXT_EVENTS_MAX - 1));
    }
    s_events[0] = e;

    char line[128];
    snprintf(line, sizeof(line), "%lu,%u,%lld,%u,%u,%u,0", (unsigned long)e.id, e.type,
             (long long)e.epoch_s, e.confidence, e.peak_mg, e.rotation_deg);
    axt_storage_append_event(line);
    if (s_lock) xSemaphoreGive(s_lock);

    ESP_LOGI(TAG, "Evento %lu: %s (confianza %u)", (unsigned long)e.id, axt_event_type_name(e.type),
             e.confidence);
    return e.id;
}

int axt_events_count(void) { return s_count; }

bool axt_events_get(int index, axt_event_t *out)
{
    if (out == NULL || index < 0 || index >= s_count) return false;
    *out = s_events[index];
    return true;
}

bool axt_events_get_by_id(uint32_t id, axt_event_t *out)
{
    for (int i = 0; i < s_count; i++) {
        if (s_events[i].id == id) {
            if (out) *out = s_events[i];
            return true;
        }
    }
    return false;
}

esp_err_t axt_events_ack(uint32_t id)
{
    if (s_lock) xSemaphoreTake(s_lock, portMAX_DELAY);
    esp_err_t result = ESP_ERR_NOT_FOUND;
    for (int i = 0; i < s_count; i++) {
        if (s_events[i].id == id) {
            s_events[i].acked = true;
            result = ESP_OK;
            break;
        }
    }
    if (result == ESP_OK) persist_all();
    if (s_lock) xSemaphoreGive(s_lock);
    return result;
}

int axt_events_pending(void)
{
    int pending = 0;
    for (int i = 0; i < s_count; i++) pending += s_events[i].acked ? 0 : 1;
    return pending;
}

uint32_t axt_events_last_id(void) { return s_count > 0 ? s_events[0].id : 0; }

const axt_event_t *axt_events_latest(void) { return s_count > 0 ? &s_events[0] : NULL; }

void axt_events_clear(void)
{
    if (s_lock) xSemaphoreTake(s_lock, portMAX_DELAY);
    s_count = 0;
    axt_storage_rewrite_events(NULL, 0);
    if (s_lock) xSemaphoreGive(s_lock);
}

const char *axt_event_type_name(uint8_t type)
{
    switch (type) {
    case AXT_EVT_FALL: return "fall_confirmed";
    case AXT_EVT_VOICE_HELP: return "voice_help_detected";
    case AXT_EVT_MANUAL_HELP: return "manual_help";
    case AXT_EVT_FALL_CANCELLED: return "fall_cancelled";
    case AXT_EVT_SYSTEM: return "system";
    default: return "unknown";
    }
}
