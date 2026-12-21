/* Deteccion local de solicitudes de ayuda con Alkove Spot (ESP32-S3). */
#include "axt_voice.h"

#include <math.h>
#include <stddef.h>

#include "axt_audio.h"
#include "axt_voice_gate.h"
#include "alk_spot.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_partition.h"
#include "spi_flash_mmap.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

#define VOICE_MODEL_LABEL "voice_model"
#define VOICE_MODEL_SUBTYPE 0x40
#define PCM_BLOCK 512U
#define VOICE_TASK_STACK 12288U
#define VOICE_TASK_PRIORITY 4
#define SPOT_STEPS_PER_CALL 8U
#define VOICE_MODEL_BYTES 2860168U

/* Historial de RMS por bloques de 32 ms para el chequeo de nivel. */
#define RMS_HISTORY 128U   /* 4,1 s */
#define RMS_BLOCK_MS 32U

/* Diagnostico para ajustar umbrales en campo: 1 registra pico RMS cada
 * segundo (solo para pruebas; en uso normal dejar 0). */
#ifndef AXT_VOICE_DIAG_LEVELS
#define AXT_VOICE_DIAG_LEVELS 0
#endif
#define SCORE_LOG_INTERVAL_MS 1000U
#define SCORE_LOG_MIN (-3.0f)   /* igual que log_scores de Alkove Spot */

/* Umbrales que compila Lex para espanol (Word.thresholds de alkove 0.5.0). */
#define SPOT_THRESHOLD_ANYWHERE (-1.18f)
#define SPOT_THRESHOLD_PAUSE (-1.95f)

static const char *TAG = "axt_voice";

/* Secuencias foneticas compiladas con alkove==0.5.0 y alkove-esphome==0.1.0
 * (ids de Lex, 1..58) para Spot esphome-v0.1.0. La probabilidad p es la del
 * compilador; los umbrales se pasan en alk_spot_add_variant. */
static const uint32_t WORD_AYUDA[] = {12, 28, 4, 55, 12};
static const uint32_t PHRASE_NECESITO_AYUDA[] = {44, 5, 54, 5, 39, 1, 33, 8, 12, 28, 4, 55, 12};
static const uint32_t WORD_AUXILIO[] = {12, 29, 57, 39, 1, 47, 28, 8};
static const uint32_t PHRASE_ME_SIENTO_MAL[] = {43, 5, 39, 28, 5, 44, 33, 8, 43, 12, 47};
static const uint32_t PHRASE_NECESITO_ASISTENCIA[] = {44, 5, 54, 5, 39, 1, 33, 8, 12,
                                                       39, 1, 39, 33, 5, 44, 54, 28, 12};

static const struct {
    const char *name;
    const uint32_t *ids;
    size_t count;
    float p;
} k_words[] = {
    {"ayuda", WORD_AYUDA, sizeof(WORD_AYUDA) / sizeof(WORD_AYUDA[0]), 0.9999f},
    {"necesito ayuda", PHRASE_NECESITO_AYUDA,
     sizeof(PHRASE_NECESITO_AYUDA) / sizeof(PHRASE_NECESITO_AYUDA[0]), 0.9857f},
    {"auxilio", WORD_AUXILIO, sizeof(WORD_AUXILIO) / sizeof(WORD_AUXILIO[0]), 0.9959f},
    {"me siento mal", PHRASE_ME_SIENTO_MAL,
     sizeof(PHRASE_ME_SIENTO_MAL) / sizeof(PHRASE_ME_SIENTO_MAL[0]), 0.9974f},
    {"necesito asistencia", PHRASE_NECESITO_ASISTENCIA,
     sizeof(PHRASE_NECESITO_ASISTENCIA) / sizeof(PHRASE_NECESITO_ASISTENCIA[0]), 0.9806f},
};
#define WORD_COUNT (sizeof(k_words) / sizeof(k_words[0]))

static const uint8_t *s_model_data;
static size_t s_model_size;
static esp_partition_mmap_handle_t s_model_map;
static void *s_spot_scratch;
static alk_spot *s_spot;
static TaskHandle_t s_task;
static SemaphoreHandle_t s_status_mutex;
static axt_voice_cb_t s_callback;
static axt_voice_status_t s_status;
static volatile bool s_enabled;
static volatile bool s_running;
static volatile bool s_reset_pending;
static uint8_t s_threshold = AXT_VOICE_GATE_DEFAULT_THRESHOLD;
static axt_voice_gate_t s_gate;

/* Anillo de RMS de los ultimos 4 s. */
static uint16_t s_rms_hist[RMS_HISTORY];
static uint32_t s_rms_count;
static uint32_t s_rms_head;
static uint32_t s_score_log_ms;
static uint16_t s_rms_peak_second;

static uint32_t now_ms(void)
{
    return (uint32_t)(esp_timer_get_time() / 1000);
}

static void set_voice_status(uint8_t cls, uint16_t confidence, uint16_t rms)
{
    if (s_status_mutex != NULL && xSemaphoreTake(s_status_mutex, pdMS_TO_TICKS(20)) == pdTRUE) {
        s_status.cls = cls;
        s_status.confidence = confidence;
        s_status.rms = rms;
        s_status.windows++;
        xSemaphoreGive(s_status_mutex);
    }
}

static void push_rms(uint16_t rms)
{
    s_rms_hist[s_rms_head] = rms;
    s_rms_head = (s_rms_head + 1U) % RMS_HISTORY;
    s_rms_count++;
}

/*
 * Estima el pico de RMS de la ventana detectada y el ruido de fondo (mediana
 * de los bloques anteriores). Como la deteccion termina en el bloque actual,
 * "la ventana" se cuenta hacia atras desde el ultimo bloque recibido.
 */
static void rms_window_stats(const alk_wake *wake, uint16_t *peak_rms, uint16_t *background_rms)
{
    *peak_rms = 0;
    *background_rms = 0;
    if (wake == NULL) return;

    float duration = wake->end - wake->start;
    if (!(duration > 0.0f)) duration = 0.5f;
    size_t window = (size_t)(duration * 1000.0f / (float)RMS_BLOCK_MS) + 3U;
    if (window > RMS_HISTORY / 2U) window = RMS_HISTORY / 2U;

    size_t available = s_rms_count < RMS_HISTORY ? (size_t)s_rms_count : (size_t)RMS_HISTORY;
    if (window > available) window = available;

    uint16_t peak = 0;
    for (size_t i = 1; i <= window; ++i) {
        const size_t idx = (s_rms_head + RMS_HISTORY - i) % RMS_HISTORY;
        if (s_rms_hist[idx] > peak) peak = s_rms_hist[idx];
    }

    uint16_t bg[64];
    size_t bg_n = 0;
    const size_t wanted = 64U;
    for (size_t i = window + 1; i <= available && bg_n < wanted; ++i) {
        const size_t idx = (s_rms_head + RMS_HISTORY - i) % RMS_HISTORY;
        bg[bg_n++] = s_rms_hist[idx];
    }
    uint16_t background = 0;
    if (bg_n > 0) {
        for (size_t i = 1; i < bg_n; ++i) {
            const uint16_t v = bg[i];
            size_t j = i;
            while (j > 0 && bg[j - 1] > v) {
                bg[j] = bg[j - 1];
                --j;
            }
            bg[j] = v;
        }
        background = bg[bg_n / 2U];
    }

    *peak_rms = peak;
    *background_rms = background;
}

static esp_err_t load_spot(void)
{
    const esp_partition_t *partition = esp_partition_find_first(
        ESP_PARTITION_TYPE_DATA, VOICE_MODEL_SUBTYPE, VOICE_MODEL_LABEL);
    if (partition == NULL) {
        ESP_LOGE(TAG, "no existe la particion voice_model; no se activa la deteccion de voz");
        return ESP_ERR_NOT_FOUND;
    }
    if (partition->size < 0x100000U || partition->size > 0x400000U) {
        ESP_LOGE(TAG, "tamano inesperado de voice_model: %lu", (unsigned long)partition->size);
        return ESP_ERR_INVALID_SIZE;
    }

    esp_err_t err = esp_partition_mmap(partition, 0, partition->size, SPI_FLASH_MMAP_DATA,
                                       (const void **)&s_model_data, &s_model_map);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "no se pudo mapear voice_model: %s", esp_err_to_name(err));
        return err;
    }
    s_model_size = VOICE_MODEL_BYTES;

    const size_t scratch_size = alk_spot_scratch_size();
    ESP_LOGI(TAG, "Spot scratch %u B, internal libre %u B, bloque DMA max %u B",
             (unsigned)scratch_size,
             (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT),
             (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_DMA));
    s_spot_scratch = heap_caps_aligned_alloc(16, scratch_size + 16,
                                              MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    if (s_spot_scratch == NULL) {
        ESP_LOGE(TAG, "RAM interna insuficiente para el scratch de Spot (%u bytes)",
                 (unsigned)scratch_size);
        return ESP_ERR_NO_MEM;
    }
    alk_spot_set_scratch(s_spot_scratch);
    s_spot = alk_spot_new(s_model_data, s_model_size, SPOT_STEPS_PER_CALL);
    if (s_spot == NULL) {
        ESP_LOGE(TAG, "Spot no pudo cargar el modelo espanol desde voice_model");
        return ESP_ERR_INVALID_RESPONSE;
    }

    for (size_t i = 0; i < WORD_COUNT; ++i) {
        alk_spot_add_variant(s_spot, k_words[i].name, k_words[i].ids, k_words[i].count,
                             k_words[i].p, 0, SPOT_THRESHOLD_ANYWHERE, SPOT_THRESHOLD_PAUSE);
    }
    alk_spot_set_context(s_spot, 2); /* despues de pausa y dentro de una frase */

    if (s_status_mutex != NULL && xSemaphoreTake(s_status_mutex, pdMS_TO_TICKS(20)) == pdTRUE) {
        s_status.model_loaded = true;
        s_status.demo_model = false;
        xSemaphoreGive(s_status_mutex);
    }
    ESP_LOGI(TAG,
             "modelo Alkove Spot espanol cargado (%u bytes); palabras: ayuda, necesito ayuda, "
             "auxilio, me siento mal, necesito asistencia",
             (unsigned)s_model_size);
    return ESP_OK;
}

static uint16_t block_rms(const int16_t *pcm, size_t n)
{
    uint64_t sum = 0;
    for (size_t i = 0; i < n; ++i) {
        const int32_t sample = pcm[i];
        sum += (uint64_t)(sample * sample);
    }
    if (n == 0) return 0;
    return (uint16_t)sqrtf((float)sum / (float)n);
}

static void handle_wake(const alk_wake *wake, uint16_t peak_rms, uint16_t background_rms)
{
    if (wake == NULL || wake->word >= WORD_COUNT) return;
    const char *word = k_words[wake->word].name;
    const uint32_t t = now_ms();
    const axt_voice_gate_result_t result =
        axt_voice_gate_evaluate(&s_gate, (uint8_t)wake->word, wake->score, wake->threshold,
                                peak_rms, background_rms, t);
    if (result == AXT_VOICE_GATE_NONE) return;

    const float threshold = axt_voice_gate_threshold(&s_gate, wake->threshold);
    if (result != AXT_VOICE_GATE_ACCEPT) {
        ESP_LOGI(TAG, "candidato '%s' score %.3f umbral %.3f pico %u fondo %u: %s",
                 word, wake->score, threshold, (unsigned)peak_rms, (unsigned)background_rms,
                 axt_voice_gate_result_name(result));
        return;
    }

    /* Convierte el score LLR a una escala de pantalla; no es una probabilidad. */
    const float excess = wake->score - threshold;
    uint16_t displayed_score = (uint16_t)s_threshold * 10U;
    if (excess > 0.0f) {
        float adjusted = (float)displayed_score + excess * 100.0f;
        displayed_score = adjusted > 1000.0f ? 1000U : (uint16_t)adjusted;
    }

    if (s_status_mutex != NULL && xSemaphoreTake(s_status_mutex, pdMS_TO_TICKS(20)) == pdTRUE) {
        s_status.cls = AXT_VOICE_HELP;
        s_status.confidence = displayed_score;
        s_status.help_events++;
        xSemaphoreGive(s_status_mutex);
    }
    ESP_LOGW(TAG,
             "palabra de auxilio '%s' detectada (score %.3f; umbral %.3f; pico %u; fondo %u; "
             "ventana %.2f-%.2f s)",
             word, wake->score, threshold, (unsigned)peak_rms, (unsigned)background_rms,
             wake->start, wake->end);
    if (s_callback != NULL) s_callback(AXT_VOICE_HELP, displayed_score);
}


static void voice_task(void *arg)
{
    (void)arg;
    if (load_spot() != ESP_OK) {
        s_running = false;
        s_task = NULL;
        vTaskDelete(NULL);
        return;
    }

    int16_t pcm[PCM_BLOCK];
    alk_wake wakes[4];
    s_score_log_ms = now_ms();
    ESP_LOGI(TAG, "tarea de escucha iniciada (16 kHz, umbral %u%%)", s_threshold);
    while (true) {
        if (s_reset_pending) {
            alk_spot_reset(s_spot);
            s_reset_pending = false;
        }
        const size_t got = axt_audio_read(pcm, PCM_BLOCK, 500);
        if (got == 0) continue;
        const uint16_t rms = block_rms(pcm, got);
        if (!s_enabled) {
            set_voice_status(AXT_VOICE_NONE, 0, rms);
            continue;
        }

        push_rms(rms);
        if (rms > s_rms_peak_second) s_rms_peak_second = rms;
        const size_t count = alk_spot_push(s_spot, pcm, got, wakes,
                                           sizeof(wakes) / sizeof(wakes[0]));
        set_voice_status(rms > 220 ? AXT_VOICE_SPEECH : AXT_VOICE_NOISE, 0, rms);
        for (size_t i = 0; i < count; ++i) {
            uint16_t peak = 0, background = 0;
            rms_window_stats(&wakes[i], &peak, &background);
            handle_wake(&wakes[i], peak, background);
        }
        const uint32_t now = now_ms();
        if ((uint32_t)(now - s_score_log_ms) >= SCORE_LOG_INTERVAL_MS) {
            const float best = alk_spot_take_best(s_spot);
#if AXT_VOICE_DIAG_LEVELS
            if (best > SCORE_LOG_MIN || s_rms_peak_second > 150U) {
                ESP_LOGI(TAG, "diag: mejor score %.3f, pico RMS %u", best,
                         (unsigned)s_rms_peak_second);
            }
#else
            if (best > SCORE_LOG_MIN) {
                ESP_LOGI(TAG, "mejor score %.3f en el ultimo segundo (pico RMS %u)", best,
                         (unsigned)s_rms_peak_second);
            }
#endif
            s_rms_peak_second = 0;
            s_score_log_ms = now;
        }
        vTaskDelay(1);
    }
}

esp_err_t axt_voice_init(axt_voice_cb_t callback)
{
    if (s_status_mutex != NULL) return ESP_OK;
    s_callback = callback;
    axt_voice_gate_init(&s_gate);
    axt_voice_gate_set_threshold(&s_gate, s_threshold);
    s_status_mutex = xSemaphoreCreateMutex();
    return s_status_mutex == NULL ? ESP_ERR_NO_MEM : ESP_OK;
}

esp_err_t axt_voice_start(void)
{
    if (s_running) return ESP_OK;
    if (s_task != NULL) return ESP_ERR_INVALID_STATE;
    s_running = true;
    if (xTaskCreatePinnedToCore(voice_task, "axt_voice", VOICE_TASK_STACK, NULL,
                                VOICE_TASK_PRIORITY, &s_task, 1) != pdPASS) {
        s_running = false;
        return ESP_ERR_NO_MEM;
    }
    return ESP_OK;
}

void axt_voice_set_enabled(bool enabled)
{
    if (enabled != s_enabled) s_reset_pending = true;
    s_enabled = enabled;
    if (!enabled && s_status_mutex != NULL &&
        xSemaphoreTake(s_status_mutex, pdMS_TO_TICKS(20)) == pdTRUE) {
        s_status.cls = AXT_VOICE_NONE;
        s_status.confidence = 0;
        xSemaphoreGive(s_status_mutex);
    }
}

bool axt_voice_enabled(void) { return s_enabled; }

void axt_voice_set_threshold(uint8_t percent)
{
    s_threshold = percent < 50 ? 50 : (percent > 95 ? 95 : percent);
    axt_voice_gate_set_threshold(&s_gate, s_threshold);
}

uint8_t axt_voice_threshold(void) { return s_threshold; }

void axt_voice_get_status(axt_voice_status_t *out)
{
    if (out == NULL) return;
    if (s_status_mutex != NULL && xSemaphoreTake(s_status_mutex, pdMS_TO_TICKS(20)) == pdTRUE) {
        *out = s_status;
        xSemaphoreGive(s_status_mutex);
    } else {
        *out = s_status;
    }
}

const char *axt_voice_class_name(uint8_t cls)
{
    switch (cls) {
    case AXT_VOICE_NOISE: return "ruido";
    case AXT_VOICE_SPEECH: return "voz";
    case AXT_VOICE_HELP: return "ayuda";
    case AXT_VOICE_UNKNOWN: return "no reconocido";
    default: return "sin datos";
    }
}

esp_err_t axt_voice_reload_model(void)
{
    return s_spot != NULL ? ESP_OK : ESP_ERR_INVALID_STATE;
}
