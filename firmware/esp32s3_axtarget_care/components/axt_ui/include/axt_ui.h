/*
 * Interfaz LVGL 8.3 para la pantalla circular de 412 × 412 px.
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    AXT_SCREEN_HOME = 0,             /* R01 */
    AXT_SCREEN_MENU,                 /* R02 */
    AXT_SCREEN_HEALTH,               /* R03 */
    AXT_SCREEN_MEASURING,            /* R04 */
    AXT_SCREEN_NO_READING,           /* R05 */
    AXT_SCREEN_PROTECTION,           /* R06 */
    AXT_SCREEN_PROTECTION_PAUSED,    /* R07 */
    AXT_SCREEN_ALERT,                /* R08 */
    AXT_SCREEN_HELP,                 /* R09 */
    AXT_SCREEN_HELP_SENDING,         /* R10 */
    AXT_SCREEN_HELP_SENT,            /* R11 */
    AXT_SCREEN_OFFLINE,              /* R12 */
    AXT_SCREEN_VOICE_MEMO,           /* R13 */
    AXT_SCREEN_RECORDING,            /* R14 */
    AXT_SCREEN_NOTE_SAVED,           /* R15 */
    AXT_SCREEN_SETTINGS,             /* R16 */
    AXT_SCREEN_PAIRING,              /* R17 */
    AXT_SCREEN_SOUND,                /* R18 */
    AXT_SCREEN_BRIGHTNESS,           /* R19 */
    AXT_SCREEN_LOCK,                 /* R20 */
    AXT_SCREEN_TIME,
    AXT_SCREEN_COUNT
} axt_screen_t;

typedef struct {
    int64_t epoch_s;
    int bpm;
    int spo2;
    uint8_t quality;
    bool finger;
    bool sensor_ok;
    uint8_t battery;
    bool ble;
    bool wifi;
    bool monitoring;
    bool fall_enabled;
    bool voice_enabled;
    uint8_t voice_cls;
    uint16_t voice_conf;
    uint32_t fall_count;
    bool imu_ok;
    bool fall_busy;
    int32_t imu_magnitude_mg;
    bool imu_reference_ready;
    float imu_reference_angle_deg;
    float fall_rotation_deg;
    const char *fall_phase;
    char net_ip[16];
    char fingerprint[20];
} axt_ui_state_t;

typedef struct {
    void (*on_help_request)(void);
    void (*on_alert_cancel)(void);
    void (*on_alert_send_now)(void);
    void (*on_monitoring_toggle)(bool enabled);
    void (*on_fall_toggle)(bool enabled);
    void (*on_voice_toggle)(bool enabled);
    void (*on_voice_threshold)(uint8_t percent);
    void (*on_brightness)(uint8_t percent);
    void (*on_volume)(uint8_t percent);
    void (*on_tz_offset)(int16_t minutes);
    void (*on_time_adjust)(int32_t delta_seconds);
    void (*on_calibrate)(void);
    void (*on_audio_test)(void);
} axt_ui_callbacks_t;

esp_err_t axt_ui_init(const axt_ui_callbacks_t *callbacks);
void axt_ui_update(const axt_ui_state_t *state);
void axt_ui_show_screen(axt_screen_t screen);
void axt_ui_toggle_display(void);
void axt_ui_show_alert(void);
void axt_ui_hide_alert(void);
bool axt_ui_alert_visible(void);
uint32_t axt_ui_countdown(void);
void axt_ui_set_settings(const void *settings);

#ifdef __cplusplus
}
#endif
