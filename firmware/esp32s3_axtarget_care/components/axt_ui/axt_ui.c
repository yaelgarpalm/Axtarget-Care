/*
 * Interfaz de usuario (LVGL 8.3).
 *
 * Identidad visual adaptada de Figma, página "03 · Tzinda · Reloj circular":
 *   fondo #07080C · superficie #141821 · azul #1558D6 · rojo #CE1647
 *   verde #00A776 · oro #EFB83E · texto #F6F7FB · secundario #9BA4B4
 * La composición conserva un área segura centrada para el recorte circular.
 *
 * Toda modificación de objetos LVGL se hace con axt_display_lock().
 */
#include "axt_ui.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "axt_board.h"
#include "axt_display.h"
#include "axt_events.h"
#include "axt_storage.h"
#include "axt_voice.h"
#include "extra/libs/tiny_ttf/lv_tiny_ttf.h"
#include "lvgl.h"

extern const lv_img_dsc_t axt_logo;
extern const uint8_t _binary_montserrat_medium_ttf_start[] asm("_binary_montserrat_medium_ttf_start");
extern const uint8_t _binary_montserrat_medium_ttf_end[] asm("_binary_montserrat_medium_ttf_end");

#define COL_PERSIAN 0x0047AB
#define COL_RED 0xCC1940
#define COL_GREEN 0x087846
#define COL_GOLD 0xF1C24A
#define COL_WHITE 0xF4F5F9
#define COL_INK 0x0D0D0D
#define COL_MUTED 0x526063
#define COL_CARD 0xFFFFFF
#define COL_LINE 0xE2E5EC

static lv_obj_t *s_scr[AXT_SCREEN_COUNT];
static lv_obj_t *s_time;
static lv_obj_t *s_date;
static lv_obj_t *s_batt;
static lv_obj_t *s_conn;
static lv_obj_t *s_home_bpm;
static lv_obj_t *s_home_spo2;
static lv_obj_t *s_pill;
static lv_obj_t *s_pill_text;
static lv_obj_t *s_home_voice;
static lv_obj_t *s_health_bpm;
static lv_obj_t *s_health_spo2;
static lv_obj_t *s_health_quality;
static lv_obj_t *s_health_note;
static lv_obj_t *s_chart;
static lv_chart_series_t *s_chart_series;
static lv_obj_t *s_fall_switch;
static lv_obj_t *s_monitor_switch;
static lv_obj_t *s_fall_count;
static lv_obj_t *s_events_title;
static lv_obj_t *s_event_labels[3];
static lv_obj_t *s_protection_sensor[2];
static lv_obj_t *s_protection_phase[2];
static lv_obj_t *s_protection_status[2];
static lv_obj_t *s_protection_base[2];
static lv_obj_t *s_alert_count;
static lv_obj_t *s_alert_hint;
static lv_obj_t *s_help_button_label;
static lv_obj_t *s_help_info;
static lv_obj_t *s_settings_ssid;
static lv_obj_t *s_settings_ip;
static lv_obj_t *s_settings_fp;
static lv_obj_t *s_settings_tz;
static lv_obj_t *s_voice_switch;
static lv_obj_t *s_bright_slider;
static lv_obj_t *s_volume_slider;
static lv_obj_t *s_threshold_slider;
static lv_obj_t *s_memo_timer_label;
static lv_obj_t *s_brightness_value;
static lv_obj_t *s_lock_time;
static lv_obj_t *s_lock_date;
static lv_obj_t *s_adjust_time;
static uint8_t s_locked_brightness = 70;
static const lv_font_t *s_font_16;
static const lv_font_t *s_font_20;
static const lv_font_t *s_font_28;
static const lv_font_t *s_font_48;
static const lv_font_t *s_font_64;

static axt_ui_callbacks_t s_cb;
static axt_ui_state_t s_state;
static int16_t s_tz_min;
static uint32_t s_countdown;
static bool s_alert_visible;
static bool s_display_off;
static lv_timer_t *s_alert_timer;
static lv_timer_t *s_help_hold_timer;
static uint32_t s_help_hold_started;
static bool s_help_hold_active;
static bool s_help_hold_fired;
static lv_style_t s_style_card;
static lv_style_t s_style_btn;
static bool s_styles_ready;
static axt_screen_t s_current = AXT_SCREEN_HOME;
static axt_screen_t s_previous = AXT_SCREEN_HOME;
static axt_screen_t s_alert_return = AXT_SCREEN_HOME;
static lv_indev_t *s_last_touch_indev;

static void fmt_time(int64_t epoch_s, int16_t tz_min, char *out, size_t len);
static void fmt_date(int64_t epoch_s, int16_t tz_min, char *out, size_t len);

static lv_color_t c(uint32_t hex) { return lv_color_hex(hex); }

static const lv_font_t *ttf_font(lv_coord_t size, const lv_font_t *fallback)
{
    const size_t ttf_size = (size_t)(_binary_montserrat_medium_ttf_end - _binary_montserrat_medium_ttf_start);
    size_t cache_size = (size_t)size * (size_t)size * 4U;
    if (cache_size < 4096U) cache_size = 4096U;
    lv_font_t *font = lv_tiny_ttf_create_data_ex(_binary_montserrat_medium_ttf_start, ttf_size, size, cache_size);
    if (font == NULL) return fallback;
    font->fallback = fallback;
    return font;
}

static void fonts_init(void)
{
    if (s_font_16) return;
    s_font_16 = ttf_font(16, &lv_font_montserrat_16);
    s_font_20 = ttf_font(20, &lv_font_montserrat_20);
    s_font_28 = ttf_font(28, &lv_font_montserrat_28);
    s_font_48 = ttf_font(48, &lv_font_montserrat_48);
    s_font_64 = ttf_font(64, &lv_font_montserrat_48);
}

static void styles_init(void)
{
    if (s_styles_ready) return;
    lv_style_init(&s_style_card);
    lv_style_set_bg_color(&s_style_card, c(COL_CARD));
    lv_style_set_bg_opa(&s_style_card, LV_OPA_COVER);
    lv_style_set_radius(&s_style_card, 18);
    lv_style_set_border_width(&s_style_card, 1);
    lv_style_set_border_color(&s_style_card, c(COL_LINE));
    lv_style_set_pad_all(&s_style_card, 10);

    lv_style_init(&s_style_btn);
    lv_style_set_radius(&s_style_btn, LV_RADIUS_CIRCLE);
    lv_style_set_bg_color(&s_style_btn, c(COL_PERSIAN));
    lv_style_set_text_color(&s_style_btn, lv_color_white());
    lv_style_set_shadow_width(&s_style_btn, 0);
    s_styles_ready = true;
}

static lv_obj_t *base_screen(void)
{
    lv_obj_t *scr = lv_obj_create(NULL);
    lv_obj_set_style_bg_color(scr, c(COL_WHITE), 0);
    lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);
    lv_obj_clear_flag(scr, LV_OBJ_FLAG_SCROLLABLE);
    return scr;
}

static lv_obj_t *mk_label(lv_obj_t *parent, const char *text, const lv_font_t *font, uint32_t color)
{
    /* LVGL private-use glyphs need the bundled symbol font, not the TTF. */
    const bool symbol_text = text && (uint8_t)text[0] == 0xEF;
    if (!symbol_text) {
        if (font == &lv_font_montserrat_16) font = s_font_16 ? s_font_16 : font;
        else if (font == &lv_font_montserrat_20) font = s_font_20 ? s_font_20 : font;
        else if (font == &lv_font_montserrat_28) font = s_font_28 ? s_font_28 : font;
        else if (font == &lv_font_montserrat_48) font = s_font_48 ? s_font_48 : font;
    }
    lv_obj_t *l = lv_label_create(parent);
    lv_label_set_text(l, text);
    lv_obj_set_style_text_font(l, font, 0);
    lv_obj_set_style_text_color(l, c(color), 0);
    return l;
}

static lv_obj_t *mk_card(lv_obj_t *parent, int w, int h)
{
    lv_obj_t *card = lv_obj_create(parent);
    lv_obj_remove_style_all(card);
    lv_obj_add_style(card, &s_style_card, 0);
    lv_obj_set_size(card, w, h);
    lv_obj_clear_flag(card, LV_OBJ_FLAG_SCROLLABLE);
    return card;
}

static void load_screen(axt_screen_t screen)
{
    lv_indev_t *indev = lv_indev_get_act();
    if (indev) s_last_touch_indev = indev;
    if (s_last_touch_indev) lv_indev_wait_release(s_last_touch_indev);
    lv_scr_load(s_scr[screen]);
    s_current = screen;
}

static void go_back(void)
{
    axt_screen_t target = s_previous;
    if (target == AXT_SCREEN_ALERT || target == s_current || target >= AXT_SCREEN_COUNT) {
        target = AXT_SCREEN_HOME;
    }
    s_previous = AXT_SCREEN_HOME;
    load_screen(target);
}

static void back_event(lv_event_t *e)
{
    (void)e;
    if (!axt_display_lock(500)) return;
    go_back();
    axt_display_unlock();
}

static void title(lv_obj_t *scr, const char *text)
{
    lv_obj_t *back = lv_btn_create(scr);
    lv_obj_remove_style_all(back);
    lv_obj_set_style_bg_color(back, c(COL_CARD), 0);
    lv_obj_set_style_bg_opa(back, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(back, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_size(back, 58, 58);
    lv_obj_align(back, LV_ALIGN_TOP_MID, 0, 10);
    lv_obj_add_event_cb(back, back_event, LV_EVENT_CLICKED, NULL);
    lv_obj_t *bl = mk_label(back, LV_SYMBOL_LEFT, &lv_font_montserrat_20, COL_INK);
    lv_obj_center(bl);

    lv_obj_t *l = mk_label(scr, text, &lv_font_montserrat_20, COL_INK);
    lv_obj_align(l, LV_ALIGN_TOP_MID, 0, 56);
}

static void screen_nav_cb(lv_event_t *e)
{
    axt_screen_t target = (axt_screen_t)(intptr_t)lv_event_get_user_data(e);
    axt_ui_show_screen(target);
}

static lv_obj_t *nav_button(lv_obj_t *parent, const char *text, int width, int height,
                            int y, uint32_t color, axt_screen_t target)
{
    lv_obj_t *btn = lv_btn_create(parent);
    lv_obj_add_style(btn, &s_style_btn, 0);
    lv_obj_set_style_bg_color(btn, c(color), 0);
    lv_obj_set_size(btn, width, height);
    lv_obj_align(btn, LV_ALIGN_TOP_MID, 0, y);
    lv_obj_add_event_cb(btn, screen_nav_cb, LV_EVENT_CLICKED, (void *)(intptr_t)target);
    lv_obj_t *label = mk_label(btn, text, &lv_font_montserrat_16,
                               color == COL_CARD ? COL_INK : 0xFFFFFF);
    lv_obj_center(label);
    return btn;
}

static lv_obj_t *nav_arrow_button(lv_obj_t *parent, const char *symbol, int x,
                                  axt_screen_t target)
{
    lv_obj_t *btn = lv_btn_create(parent);
    lv_obj_remove_style_all(btn);
    lv_obj_set_size(btn, 58, 58);
    lv_obj_set_style_radius(btn, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(btn, c(COL_CARD), 0);
    lv_obj_set_style_bg_opa(btn, LV_OPA_COVER, 0);
    if (x < 0) lv_obj_align(btn, LV_ALIGN_LEFT_MID, 14, 10);
    else lv_obj_align(btn, LV_ALIGN_RIGHT_MID, -14, 10);
    lv_obj_add_event_cb(btn, screen_nav_cb, LV_EVENT_CLICKED, (void *)(intptr_t)target);
    lv_obj_t *label = mk_label(btn, symbol, &lv_font_montserrat_28, COL_INK);
    lv_obj_center(label);
    lv_obj_add_flag(label, LV_OBJ_FLAG_EVENT_BUBBLE);
    return btn;
}

static void menu_clicked(lv_event_t *e)
{
    (void)e;
    axt_ui_show_screen(AXT_SCREEN_MENU);
}

/* ---------- Pantalla principal ---------- */

static void help_clicked(lv_event_t *e)
{
    (void)e;
    axt_ui_show_screen(AXT_SCREEN_HELP);
}

static void health_clicked(lv_event_t *e)
{
    (void)e;
    axt_ui_show_screen(AXT_SCREEN_HEALTH);
}

static void protection_clicked(lv_event_t *e)
{
    (void)e;
    axt_ui_show_screen(s_state.monitoring ? AXT_SCREEN_PROTECTION : AXT_SCREEN_PROTECTION_PAUSED);
}

static void settings_clicked(lv_event_t *e)
{
    (void)e;
    axt_ui_show_screen(AXT_SCREEN_SETTINGS);
}

static void home_open_pulse(lv_event_t *e)
{
    (void)e;
    axt_ui_show_screen(AXT_SCREEN_HEALTH);
}

static lv_obj_t *pulse_icon(lv_obj_t *parent, uint32_t color)
{
    static const lv_point_t points[] = {
        {0, 17}, {12, 17}, {18, 17}, {24, 3}, {31, 32}, {38, 9}, {44, 17}, {60, 17}
    };
    lv_obj_t *line = lv_line_create(parent);
    lv_line_set_points(line, points, sizeof(points) / sizeof(points[0]));
    lv_obj_set_size(line, 60, 36);
    lv_obj_set_style_line_color(line, c(color), 0);
    lv_obj_set_style_line_width(line, 3, 0);
    lv_obj_set_style_line_rounded(line, true, 0);
    lv_obj_clear_flag(line, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    return line;
}

static void home_action(lv_obj_t *scr, int x, const char *icon, const char *label,
                        uint32_t color, lv_event_cb_t cb)
{
    lv_obj_t *btn = lv_btn_create(scr);
    lv_obj_remove_style_all(btn);
    lv_obj_set_size(btn, 96, 96);
    lv_obj_set_style_radius(btn, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(btn, c(COL_CARD), 0);
    lv_obj_set_style_bg_opa(btn, LV_OPA_COVER, 0);
    lv_obj_set_style_shadow_width(btn, 0, 0);
    lv_obj_add_flag(btn, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_align(btn, LV_ALIGN_TOP_MID, x, 238);
    lv_obj_add_event_cb(btn, cb, LV_EVENT_CLICKED, NULL);
    lv_obj_t *ico;
    if (strcmp(icon, "PULSE") == 0) {
        ico = pulse_icon(btn, color);
        lv_obj_align(ico, LV_ALIGN_TOP_MID, 0, 16);
    } else {
        ico = mk_label(btn, icon, &lv_font_montserrat_28, color);
        lv_obj_align(ico, LV_ALIGN_TOP_MID, 0, 10);
    }
    lv_obj_t *name = mk_label(btn, label, &lv_font_montserrat_16, COL_INK);
    lv_obj_align(name, LV_ALIGN_BOTTOM_MID, 0, -12);
    lv_obj_add_flag(ico, LV_OBJ_FLAG_EVENT_BUBBLE);
    lv_obj_add_flag(name, LV_OBJ_FLAG_EVENT_BUBBLE);
}

static void build_home(void)
{
    lv_obj_t *scr = base_screen();
    s_scr[AXT_SCREEN_HOME] = scr;

    lv_obj_t *brand = mk_label(scr, "AXTARGET", &lv_font_montserrat_20, COL_INK);
    lv_obj_align(brand, LV_ALIGN_TOP_MID, 0, 32);
    lv_obj_add_flag(brand, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_flag(brand, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_add_event_cb(brand, menu_clicked, LV_EVENT_CLICKED, NULL);
    s_conn = mk_label(scr, LV_SYMBOL_BLUETOOTH, &lv_font_montserrat_16, COL_PERSIAN);
    lv_obj_align(s_conn, LV_ALIGN_TOP_MID, 88, 32);

    s_date = mk_label(scr, "", &lv_font_montserrat_16, COL_MUTED);
    lv_obj_align(s_date, LV_ALIGN_TOP_MID, 0, 76);
    s_time = mk_label(scr, "--:--", &lv_font_montserrat_48, COL_INK);
    lv_obj_set_style_text_font(s_time, s_font_64 ? s_font_64 : &lv_font_montserrat_48, 0);
    lv_obj_align(s_time, LV_ALIGN_TOP_MID, 0, 112);

    lv_obj_t *pill = lv_obj_create(scr);
    lv_obj_remove_style_all(pill);
    lv_obj_set_style_bg_color(pill, c(COL_GREEN), 0);
    lv_obj_set_style_bg_opa(pill, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(pill, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_size(pill, 196, 36);
    lv_obj_align(pill, LV_ALIGN_TOP_MID, 0, 198);
    lv_obj_clear_flag(pill, LV_OBJ_FLAG_SCROLLABLE);
    s_pill = pill;
    s_pill_text = mk_label(pill, "Protección activa", &lv_font_montserrat_16, 0xFFFFFF);
    lv_obj_center(s_pill_text);

    home_action(scr, -62, "PULSE", "Pulso", COL_RED, home_open_pulse);
    home_action(scr, 62, LV_SYMBOL_CALL, "Ayuda", COL_RED, help_clicked);
    nav_arrow_button(scr, LV_SYMBOL_RIGHT, 70, AXT_SCREEN_MENU);
    for (int i = 0; i < 3; i++) {
        lv_obj_t *dot = lv_obj_create(scr);
        lv_obj_remove_style_all(dot);
        lv_obj_set_size(dot, i == 0 ? 8 : 6, i == 0 ? 8 : 6);
        lv_obj_set_style_radius(dot, LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_bg_color(dot, c(i == 0 ? COL_PERSIAN : COL_MUTED), 0);
        lv_obj_set_style_bg_opa(dot, LV_OPA_COVER, 0);
        lv_obj_align(dot, LV_ALIGN_BOTTOM_MID, (i - 1) * 12, -16);
    }
}

static void start_measurement_cb(lv_event_t *e)
{
    (void)e;
    axt_ui_show_screen(AXT_SCREEN_MEASURING);
}

static void build_health(void)
{
    lv_obj_t *scr = base_screen();
    s_scr[AXT_SCREEN_HEALTH] = scr;
    title(scr, "Frecuencia cardíaca");

    lv_obj_t *heart = pulse_icon(scr, COL_RED);
    lv_obj_align(heart, LV_ALIGN_TOP_MID, 0, 82);
    s_health_bpm = mk_label(scr, "--", &lv_font_montserrat_48, COL_INK);
    lv_obj_align(s_health_bpm, LV_ALIGN_TOP_MID, 0, 118);
    lv_obj_t *units = mk_label(scr, "lpm", &lv_font_montserrat_16, COL_MUTED);
    lv_obj_align(units, LV_ALIGN_TOP_MID, 0, 170);
    s_health_spo2 = mk_label(scr, "SpO₂  --%", &lv_font_montserrat_20, COL_PERSIAN);
    lv_obj_align(s_health_spo2, LV_ALIGN_TOP_MID, 0, 204);

    lv_obj_t *measure = lv_btn_create(scr);
    lv_obj_add_style(measure, &s_style_btn, 0);
    lv_obj_set_size(measure, 190, 48);
    lv_obj_align(measure, LV_ALIGN_TOP_MID, 0, 250);
    lv_obj_add_event_cb(measure, start_measurement_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_t *measure_label = mk_label(measure, "Medir ahora", &lv_font_montserrat_16, 0xFFFFFF);
    lv_obj_center(measure_label);

    s_health_quality = mk_label(scr, "Sensor sin lectura", &lv_font_montserrat_16, COL_MUTED);
    lv_obj_set_width(s_health_quality, 230);
    lv_obj_set_style_text_align(s_health_quality, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(s_health_quality, LV_ALIGN_TOP_MID, 0, 310);
    s_health_note = NULL;
    s_chart = NULL;
    s_chart_series = NULL;
}

/* ---------- Protección ---------- */

static void protection_pause_clicked(lv_event_t *e)
{
    (void)e;
    if (s_cb.on_monitoring_toggle) s_cb.on_monitoring_toggle(false);
    axt_ui_show_screen(AXT_SCREEN_PROTECTION_PAUSED);
}

static void protection_resume_clicked(lv_event_t *e)
{
    (void)e;
    if (s_cb.on_monitoring_toggle) s_cb.on_monitoring_toggle(true);
    axt_ui_show_screen(AXT_SCREEN_PROTECTION);
}

static void protection_page(lv_obj_t *scr, bool active)
{
    const int slot = active ? 0 : 1;
    title(scr, "Tu protección");
    lv_obj_t *icon = mk_label(scr, active ? LV_SYMBOL_OK : LV_SYMBOL_CLOSE,
                              &lv_font_montserrat_48, active ? COL_GREEN : COL_GOLD);
    lv_obj_align(icon, LV_ALIGN_TOP_MID, 0, 92);
    s_protection_status[slot] = mk_label(scr, active ? "Detección activa" : "Detección pausada",
                                          &lv_font_montserrat_20, COL_INK);
    lv_obj_align(s_protection_status[slot], LV_ALIGN_TOP_MID, 0, 148);
    s_protection_base[slot] = mk_label(scr, "Base inicial: esperando IMU",
                                &lv_font_montserrat_16, COL_MUTED);
    lv_obj_set_width(s_protection_base[slot], 284);
    lv_obj_set_style_text_align(s_protection_base[slot], LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(s_protection_base[slot], LV_ALIGN_TOP_MID, 0, 182);
    s_protection_sensor[slot] = mk_label(scr, "IMU: --", &lv_font_montserrat_16, COL_MUTED);
    lv_obj_align(s_protection_sensor[slot], LV_ALIGN_TOP_MID, 0, 214);
    s_protection_phase[slot] = mk_label(scr, "Detector: --", &lv_font_montserrat_16, COL_MUTED);
    lv_obj_align(s_protection_phase[slot], LV_ALIGN_TOP_MID, 0, 238);
    lv_obj_t *action = lv_btn_create(scr);
    lv_obj_add_style(action, &s_style_btn, 0);
    lv_obj_set_size(action, 178, 48);
    lv_obj_align(action, LV_ALIGN_TOP_MID, 0, 278);
    lv_obj_add_event_cb(action, active ? protection_pause_clicked : protection_resume_clicked,
                        LV_EVENT_CLICKED, NULL);
    lv_obj_t *action_label = mk_label(action, active ? "Pausar" : "Activar",
                                      &lv_font_montserrat_16, 0xFFFFFF);
    lv_obj_center(action_label);
    nav_button(scr, "Volver al menu", 176, 40, 342, COL_CARD, AXT_SCREEN_MENU);
}

static void build_protection(void)
{
    lv_obj_t *scr = base_screen();
    s_scr[AXT_SCREEN_PROTECTION] = scr;
    protection_page(scr, true);
}

/* ---------- Solicitar ayuda ---------- */

static void help_status_clicked(lv_event_t *e)
{
    (void)e;
    axt_ui_show_screen(s_state.ble ? AXT_SCREEN_HELP_SENT : AXT_SCREEN_OFFLINE);
}

static void help_hold_tick(lv_timer_t *timer)
{
    (void)timer;
    if (!s_help_hold_active || s_help_hold_fired) return;
    uint32_t elapsed = lv_tick_elaps(s_help_hold_started);
    uint32_t left = elapsed >= 5000 ? 0 : (5000 - elapsed + 999) / 1000;
    char label[32];
    snprintf(label, sizeof(label), "MANTEN\n%lu s", (unsigned long)left);
    if (s_help_button_label) lv_label_set_text(s_help_button_label, label);
    if (s_help_info) lv_label_set_text(s_help_info, "Suelta para cancelar.");
    if (elapsed < 5000) return;

    s_help_hold_fired = true;
    s_help_hold_active = false;
    lv_timer_pause(s_help_hold_timer);
    if (s_cb.on_help_request) s_cb.on_help_request();
}

static void help_hold_event(lv_event_t *e)
{
    lv_event_code_t code = lv_event_get_code(e);
    if (code == LV_EVENT_PRESSED) {
        s_help_hold_started = lv_tick_get();
        s_help_hold_active = true;
        s_help_hold_fired = false;
        lv_timer_resume(s_help_hold_timer);
        return;
    }
    if (code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST) {
        s_help_hold_active = false;
        lv_timer_pause(s_help_hold_timer);
        if (!s_help_hold_fired) {
            if (s_help_button_label) lv_label_set_text(s_help_button_label, "MANTEN\n5 s");
            if (s_help_info) lv_label_set_text(s_help_info, "Mantén 5 s para pedir ayuda.");
        }
    }
}

static void build_help(void)
{
    lv_obj_t *scr = base_screen();
    s_scr[AXT_SCREEN_HELP] = scr;
    title(scr, "Solicitar ayuda");

    s_help_info = mk_label(scr, "Mantén 5 s para pedir ayuda.", &lv_font_montserrat_16, COL_MUTED);
    lv_obj_set_style_text_align(s_help_info, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(s_help_info, LV_ALIGN_TOP_MID, 0, 82);

    lv_obj_t *btn = lv_btn_create(scr);
    lv_obj_add_style(btn, &s_style_btn, 0);
    lv_obj_set_style_bg_color(btn, c(COL_RED), 0);
    lv_obj_set_size(btn, 172, 172);
    lv_obj_align(btn, LV_ALIGN_CENTER, 0, 6);
    s_help_button_label = mk_label(btn, "MANTEN\n5 s", &lv_font_montserrat_28, 0xFFFFFF);
    lv_obj_set_style_text_align(s_help_button_label, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_center(s_help_button_label);
    lv_obj_add_event_cb(btn, help_hold_event, LV_EVENT_PRESSED, NULL);
    lv_obj_add_event_cb(btn, help_hold_event, LV_EVENT_RELEASED, NULL);
    lv_obj_add_event_cb(btn, help_hold_event, LV_EVENT_PRESS_LOST, NULL);
    s_help_hold_timer = lv_timer_create(help_hold_tick, 100, NULL);
    lv_timer_pause(s_help_hold_timer);

    lv_obj_t *cancel = lv_btn_create(scr);
    lv_obj_add_style(cancel, &s_style_btn, 0);
    lv_obj_set_style_bg_opa(cancel, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(cancel, 1, 0);
    lv_obj_set_style_border_color(cancel, c(COL_LINE), 0);
    lv_obj_set_size(cancel, 160, 40);
    lv_obj_align(cancel, LV_ALIGN_BOTTOM_MID, 0, -24);
    lv_obj_add_event_cb(cancel, back_event, LV_EVENT_CLICKED, NULL);
    lv_obj_t *cl = mk_label(cancel, "Volver", &lv_font_montserrat_16, COL_MUTED);
    lv_obj_center(cl);
}

/* ---------- Alerta de caída ---------- */

static void alert_cancel_cb(lv_event_t *e)
{
    (void)e;
    if (s_cb.on_alert_cancel) s_cb.on_alert_cancel();
}

static void alert_send_cb(lv_event_t *e)
{
    (void)e;
    if (s_cb.on_alert_send_now) s_cb.on_alert_send_now();
}

static void alert_tick(lv_timer_t *t)
{
    (void)t;
    if (!s_alert_visible) return;
    if (s_countdown > 0) s_countdown--;
    if (s_alert_count) {
        char buf[8];
        snprintf(buf, sizeof(buf), "%lu", (unsigned long)s_countdown);
        lv_label_set_text(s_alert_count, buf);
    }
    if (s_countdown == 0) {
        if (s_cb.on_alert_send_now) s_cb.on_alert_send_now();
        axt_ui_hide_alert();
    }
}

static void build_alert(void)
{
    lv_obj_t *scr = lv_obj_create(NULL);
    lv_obj_set_style_bg_color(scr, c(COL_RED), 0);
    lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);
    lv_obj_clear_flag(scr, LV_OBJ_FLAG_SCROLLABLE);
    s_scr[AXT_SCREEN_ALERT] = scr;

    lv_obj_t *q = mk_label(scr, "¿Estás bien?", &lv_font_montserrat_28, 0xFFFFFF);
    lv_obj_align(q, LV_ALIGN_TOP_MID, 0, 62);

    s_alert_count = mk_label(scr, "20", &lv_font_montserrat_48, 0xFFFFFF);
    lv_obj_align(s_alert_count, LV_ALIGN_TOP_MID, 0, 112);

    s_alert_hint = mk_label(scr, "Se avisará a tus contactos", &lv_font_montserrat_16, 0xFFFFFF);
    lv_obj_align(s_alert_hint, LV_ALIGN_TOP_MID, 0, 186);

    lv_obj_t *ok = lv_btn_create(scr);
    lv_obj_remove_style_all(ok);
    lv_obj_set_style_bg_color(ok, lv_color_white(), 0);
    lv_obj_set_style_bg_opa(ok, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(ok, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_size(ok, 230, 62);
    lv_obj_align(ok, LV_ALIGN_TOP_MID, 0, 226);
    lv_obj_add_event_cb(ok, alert_cancel_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_t *ok_l = mk_label(ok, "Estoy bien", &lv_font_montserrat_20, COL_INK);
    lv_obj_center(ok_l);

    lv_obj_t *send = lv_btn_create(scr);
    lv_obj_remove_style_all(send);
    lv_obj_set_style_bg_opa(send, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(send, 2, 0);
    lv_obj_set_style_border_color(send, lv_color_white(), 0);
    lv_obj_set_style_radius(send, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_size(send, 230, 54);
    lv_obj_align(send, LV_ALIGN_TOP_MID, 0, 302);
    lv_obj_add_event_cb(send, alert_send_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_t *send_l = mk_label(send, "Enviar alerta ahora", &lv_font_montserrat_16, 0xFFFFFF);
    lv_obj_center(send_l);

    s_alert_timer = lv_timer_create(alert_tick, 1000, NULL);
    lv_timer_pause(s_alert_timer);
}

/* ---------- Configuración ---------- */

static void bright_cb(lv_event_t *e)
{
    lv_obj_t *sl = lv_event_get_target(e);
    uint8_t v = (uint8_t)lv_slider_get_value(sl);
    axt_backlight_set(v);
    if (s_cb.on_brightness) s_cb.on_brightness(v);
}

static void volume_cb(lv_event_t *e)
{
    lv_obj_t *sl = lv_event_get_target(e);
    if (s_cb.on_volume) s_cb.on_volume((uint8_t)lv_slider_get_value(sl));
}

static void threshold_cb(lv_event_t *e)
{
    lv_obj_t *sl = lv_event_get_target(e);
    if (s_cb.on_voice_threshold) s_cb.on_voice_threshold((uint8_t)lv_slider_get_value(sl));
}

static void voice_switch_cb(lv_event_t *e)
{
    lv_obj_t *sw = lv_event_get_target(e);
    if (s_cb.on_voice_toggle) s_cb.on_voice_toggle(lv_obj_has_state(sw, LV_STATE_CHECKED));
}

static void tz_cb(lv_event_t *e)
{
    int delta = (int)(intptr_t)lv_event_get_user_data(e);
    s_tz_min = (int16_t)(s_tz_min + delta * 30);
    if (s_tz_min < -720) s_tz_min = -720;
    if (s_tz_min > 840) s_tz_min = 840;
    if (s_settings_tz) {
        char buf[24];
        snprintf(buf, sizeof(buf), "UTC%+d:%02d", s_tz_min / 60, abs(s_tz_min % 60));
        lv_label_set_text(s_settings_tz, buf);
    }
    if (s_cb.on_tz_offset) s_cb.on_tz_offset(s_tz_min);
}

static lv_obj_t *settings_slider(lv_obj_t *scr, int y, int min, int max, int value, lv_event_cb_t cb,
                                 const char *caption)
{
    lv_obj_t *l = mk_label(scr, caption, &lv_font_montserrat_16, COL_INK);
    lv_obj_align(l, LV_ALIGN_TOP_LEFT, 40, y);
    lv_obj_t *sl = lv_slider_create(scr);
    lv_obj_set_width(sl, 250);
    lv_obj_align(sl, LV_ALIGN_TOP_MID, 0, y + 26);
    lv_slider_set_range(sl, min, max);
    lv_slider_set_value(sl, value, LV_ANIM_OFF);
    lv_obj_set_style_bg_color(sl, c(COL_PERSIAN), LV_PART_INDICATOR);
    lv_obj_set_style_bg_color(sl, c(COL_PERSIAN), LV_PART_KNOB);
    lv_obj_add_event_cb(sl, cb, LV_EVENT_VALUE_CHANGED, NULL);
    return sl;
}

static void menu_row(lv_obj_t *scr, int y, const char *icon, const char *caption,
                     const char *detail, axt_screen_t target)
{
    lv_obj_t *row = mk_card(scr, 264, 56);
    lv_obj_align(row, LV_ALIGN_TOP_MID, 0, y);
    lv_obj_add_flag(row, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(row, screen_nav_cb, LV_EVENT_CLICKED, (void *)(intptr_t)target);
    lv_obj_t *ico = mk_label(row, icon, &lv_font_montserrat_20, COL_PERSIAN);
    lv_obj_align(ico, LV_ALIGN_LEFT_MID, 6, 0);
    lv_obj_add_flag(ico, LV_OBJ_FLAG_EVENT_BUBBLE);
    lv_obj_t *name = mk_label(row, caption, &lv_font_montserrat_20, COL_INK);
    lv_obj_align(name, LV_ALIGN_LEFT_MID, 36, -9);
    lv_obj_add_flag(name, LV_OBJ_FLAG_EVENT_BUBBLE);
    lv_obj_t *sub = mk_label(row, detail, &lv_font_montserrat_16, COL_MUTED);
    lv_obj_align(sub, LV_ALIGN_LEFT_MID, 36, 13);
    lv_obj_add_flag(sub, LV_OBJ_FLAG_EVENT_BUBBLE);
}

static void menu_tile(lv_obj_t *scr, int x, int y, const char *icon, const char *caption,
                      uint32_t icon_color, axt_screen_t target)
{
    lv_obj_t *tile = lv_btn_create(scr);
    lv_obj_remove_style_all(tile);
    lv_obj_set_size(tile, 112, 102);
    lv_obj_set_style_bg_color(tile, c(COL_CARD), 0);
    lv_obj_set_style_bg_opa(tile, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(tile, 28, 0);
    lv_obj_set_style_shadow_width(tile, 0, 0);
    lv_obj_align(tile, LV_ALIGN_TOP_MID, x, y);
    lv_event_cb_t cb = target == AXT_SCREEN_HEALTH ? health_clicked :
                       target == AXT_SCREEN_PROTECTION ? protection_clicked : screen_nav_cb;
    lv_obj_add_event_cb(tile, cb, LV_EVENT_CLICKED, (void *)(intptr_t)target);
    lv_obj_t *ico;
    if (strcmp(icon, "PULSE") == 0) {
        ico = pulse_icon(tile, icon_color);
        lv_obj_align(ico, LV_ALIGN_TOP_MID, 0, 12);
    } else {
        ico = mk_label(tile, icon, &lv_font_montserrat_28, icon_color);
        lv_obj_align(ico, LV_ALIGN_TOP_MID, 0, 10);
    }
    lv_obj_add_flag(ico, LV_OBJ_FLAG_EVENT_BUBBLE);
    lv_obj_t *label = mk_label(tile, caption, &lv_font_montserrat_16, COL_INK);
    lv_obj_align(label, LV_ALIGN_BOTTOM_MID, 0, -10);
    lv_obj_add_flag(label, LV_OBJ_FLAG_EVENT_BUBBLE);
}

static void build_menu(void)
{
    lv_obj_t *scr = base_screen();
    s_scr[AXT_SCREEN_MENU] = scr;
    lv_obj_t *heading = mk_label(scr, "Tu reloj", &lv_font_montserrat_28, COL_INK);
    lv_obj_align(heading, LV_ALIGN_TOP_MID, 0, 34);
    menu_tile(scr, -60, 96, LV_SYMBOL_OK, "Protección", COL_GREEN, AXT_SCREEN_PROTECTION);
    menu_tile(scr, 60, 96, "PULSE", "Pulso", COL_RED, AXT_SCREEN_HEALTH);
    menu_tile(scr, -60, 212, LV_SYMBOL_AUDIO, "Voz", COL_PERSIAN, AXT_SCREEN_VOICE_MEMO);
    menu_tile(scr, 60, 212, LV_SYMBOL_SETTINGS, "Ajustes", COL_MUTED, AXT_SCREEN_SETTINGS);
    nav_arrow_button(scr, LV_SYMBOL_LEFT, -70, AXT_SCREEN_HOME);
}

static void health_result_clicked(lv_event_t *e)
{
    (void)e;
    const bool reading = s_state.sensor_ok && s_state.finger && s_state.bpm > 0;
    axt_ui_show_screen(reading ? AXT_SCREEN_HEALTH : AXT_SCREEN_NO_READING);
}

static void build_measuring(void)
{
    lv_obj_t *scr = base_screen();
    s_scr[AXT_SCREEN_MEASURING] = scr;
    title(scr, "Frecuencia cardíaca");
    lv_obj_t *ico = mk_label(scr, LV_SYMBOL_REFRESH, &lv_font_montserrat_48, COL_PERSIAN);
    lv_obj_align(ico, LV_ALIGN_TOP_MID, 0, 112);
    lv_obj_t *msg = mk_label(scr, "Midiendo pulso", &lv_font_montserrat_20, COL_INK);
    lv_obj_align(msg, LV_ALIGN_TOP_MID, 0, 182);
    lv_obj_t *hint = mk_label(scr, "Coloca el dedo sobre el sensor", &lv_font_montserrat_16, COL_MUTED);
    lv_obj_set_width(hint, 230);
    lv_obj_set_style_text_align(hint, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(hint, LV_ALIGN_TOP_MID, 0, 218);
    lv_obj_t *result = lv_btn_create(scr);
    lv_obj_add_style(result, &s_style_btn, 0);
    lv_obj_set_size(result, 168, 42);
    lv_obj_align(result, LV_ALIGN_TOP_MID, 0, 286);
    lv_obj_add_event_cb(result, health_result_clicked, LV_EVENT_CLICKED, NULL);
    lv_obj_t *result_label = mk_label(result, "Ver resultados", &lv_font_montserrat_16, 0xFFFFFF);
    lv_obj_center(result_label);
}

static void build_no_reading(void)
{
    lv_obj_t *scr = base_screen();
    s_scr[AXT_SCREEN_NO_READING] = scr;
    title(scr, "Frecuencia cardíaca");
    lv_obj_t *ico = mk_label(scr, LV_SYMBOL_WARNING, &lv_font_montserrat_48, COL_GOLD);
    lv_obj_align(ico, LV_ALIGN_TOP_MID, 0, 112);
    lv_obj_t *msg = mk_label(scr, "Sin lectura", &lv_font_montserrat_20, COL_INK);
    lv_obj_align(msg, LV_ALIGN_TOP_MID, 0, 182);
    lv_obj_t *hint = mk_label(scr, "Revisa el sensor MAX30102\ny vuelve a intentarlo.",
                              &lv_font_montserrat_16, COL_MUTED);
    lv_obj_set_style_text_align(hint, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(hint, LV_ALIGN_TOP_MID, 0, 218);
    nav_button(scr, "Reintentar", 176, 42, 286, COL_PERSIAN, AXT_SCREEN_MEASURING);
}

static void build_protection_paused(void)
{
    lv_obj_t *scr = base_screen();
    s_scr[AXT_SCREEN_PROTECTION_PAUSED] = scr;
    protection_page(scr, false);
}

static void build_help_status(axt_screen_t id, const char *title_text, const char *icon,
                              uint32_t icon_color, const char *heading, const char *detail,
                              const char *action, axt_screen_t target)
{
    lv_obj_t *scr = base_screen();
    s_scr[id] = scr;
    title(scr, title_text);
    lv_obj_t *ico = mk_label(scr, icon, &lv_font_montserrat_48, icon_color);
    lv_obj_align(ico, LV_ALIGN_TOP_MID, 0, 112);
    lv_obj_t *head = mk_label(scr, heading, &lv_font_montserrat_20, COL_INK);
    lv_obj_align(head, LV_ALIGN_TOP_MID, 0, 182);
    lv_obj_t *desc = mk_label(scr, detail, &lv_font_montserrat_16, COL_MUTED);
    lv_obj_set_width(desc, 250);
    lv_obj_set_style_text_align(desc, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(desc, LV_ALIGN_TOP_MID, 0, 214);
    if (id == AXT_SCREEN_HELP_SENDING) {
        lv_obj_t *btn = lv_btn_create(scr);
        lv_obj_add_style(btn, &s_style_btn, 0);
        lv_obj_set_size(btn, 190, 42);
        lv_obj_align(btn, LV_ALIGN_TOP_MID, 0, 286);
        lv_obj_add_event_cb(btn, help_status_clicked, LV_EVENT_CLICKED, NULL);
        lv_obj_t *label = mk_label(btn, action, &lv_font_montserrat_16, 0xFFFFFF);
        lv_obj_center(label);
    } else {
        nav_button(scr, action, 190, 42, 286, COL_PERSIAN, target);
    }
}

static void build_voice_screens(void)
{
    lv_obj_t *memo = base_screen();
    s_scr[AXT_SCREEN_VOICE_MEMO] = memo;
    title(memo, "Mensaje de voz");
    lv_obj_t *mic = mk_label(memo, LV_SYMBOL_AUDIO, &lv_font_montserrat_48, COL_PERSIAN);
    lv_obj_align(mic, LV_ALIGN_TOP_MID, 0, 112);
    lv_obj_t *desc = mk_label(memo, "Nota local en el reloj", &lv_font_montserrat_16, COL_MUTED);
    lv_obj_align(desc, LV_ALIGN_TOP_MID, 0, 182);
    nav_button(memo, "Grabar", 92, 58, 236, COL_PERSIAN, AXT_SCREEN_RECORDING);

    lv_obj_t *record = base_screen();
    s_scr[AXT_SCREEN_RECORDING] = record;
    title(record, "Grabando nota");
    lv_obj_t *time = mk_label(record, "Máx. 30 s", &lv_font_montserrat_16, COL_MUTED);
    lv_obj_align(time, LV_ALIGN_TOP_MID, 0, 100);
    s_memo_timer_label = mk_label(record, "00:00", &lv_font_montserrat_48, COL_INK);
    lv_obj_align(s_memo_timer_label, LV_ALIGN_TOP_MID, 0, 132);
    lv_obj_t *wave = mk_label(record, LV_SYMBOL_AUDIO, &lv_font_montserrat_28, COL_RED);
    lv_obj_align(wave, LV_ALIGN_TOP_MID, 0, 204);
    nav_button(record, "Detener", 112, 48, 264, COL_RED, AXT_SCREEN_NOTE_SAVED);

    lv_obj_t *saved = base_screen();
    s_scr[AXT_SCREEN_NOTE_SAVED] = saved;
    title(saved, "Nota lista");
    lv_obj_t *ok = mk_label(saved, LV_SYMBOL_OK, &lv_font_montserrat_48, COL_GREEN);
    lv_obj_align(ok, LV_ALIGN_TOP_MID, 0, 102);
    lv_obj_t *duration = mk_label(saved, "00:12", &lv_font_montserrat_28, COL_INK);
    lv_obj_align(duration, LV_ALIGN_TOP_MID, 0, 164);
    nav_button(saved, LV_SYMBOL_AUDIO " Reproducir", 184, 42, 224, COL_PERSIAN,
               AXT_SCREEN_VOICE_MEMO);
    nav_button(saved, "Inicio", 120, 34, 286, COL_CARD, AXT_SCREEN_HOME);
}

static void build_settings(void)
{
    lv_obj_t *scr = base_screen();
    s_scr[AXT_SCREEN_SETTINGS] = scr;
    title(scr, "Ajustes");
    menu_row(scr, 92, LV_SYMBOL_BLUETOOTH, "Conexión", "Estado del teléfono", AXT_SCREEN_PAIRING);
    menu_row(scr, 152, LV_SYMBOL_VOLUME_MAX, "Sonido", "Guía y volumen", AXT_SCREEN_SOUND);
    menu_row(scr, 212, LV_SYMBOL_SETTINGS, "Brillo", "Pantalla y reposo", AXT_SCREEN_BRIGHTNESS);
    menu_row(scr, 272, LV_SYMBOL_REFRESH, "Hora", "Ajustar reloj", AXT_SCREEN_TIME);
    nav_button(scr, "Bloquear", 152, 38, 340, COL_CARD, AXT_SCREEN_LOCK);
}

static void time_adjust_cb(lv_event_t *e)
{
    const int32_t delta = (int32_t)(intptr_t)lv_event_get_user_data(e);
    if (s_state.epoch_s < 100000) return;
    if (s_cb.on_time_adjust) s_cb.on_time_adjust(delta);
    s_state.epoch_s += delta;
    if (s_adjust_time) {
        char value[16];
        fmt_time(s_state.epoch_s, s_tz_min, value, sizeof(value));
        lv_label_set_text(s_adjust_time, value);
    }
}

static void time_step_button(lv_obj_t *scr, const char *text, int x, int y, int32_t seconds)
{
    lv_obj_t *btn = lv_btn_create(scr);
    lv_obj_add_style(btn, &s_style_btn, 0);
    lv_obj_set_size(btn, 100, 48);
    lv_obj_align(btn, LV_ALIGN_TOP_MID, x, y);
    lv_obj_add_event_cb(btn, time_adjust_cb, LV_EVENT_CLICKED, (void *)(intptr_t)seconds);
    lv_obj_t *label = mk_label(btn, text, &lv_font_montserrat_16, 0xFFFFFF);
    lv_obj_center(label);
}

static void build_time_settings(void)
{
    lv_obj_t *scr = base_screen();
    s_scr[AXT_SCREEN_TIME] = scr;
    title(scr, "Ajustar hora");
    s_adjust_time = mk_label(scr, "--:--", &lv_font_montserrat_48, COL_INK);
    lv_obj_align(s_adjust_time, LV_ALIGN_TOP_MID, 0, 108);
    lv_obj_t *hint = mk_label(scr, "Usa ± para corregir hora y minutos.\nLa fecha llega desde el teléfono.",
                              &lv_font_montserrat_16, COL_MUTED);
    lv_obj_set_width(hint, 290);
    lv_obj_set_style_text_align(hint, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(hint, LV_ALIGN_TOP_MID, 0, 180);
    time_step_button(scr, "−1 h", -58, 238, -3600);
    time_step_button(scr, "+1 h", 58, 238, 3600);
    time_step_button(scr, "−1 min", -58, 292, -60);
    time_step_button(scr, "+1 min", 58, 292, 60);
}

static void build_pairing(void)
{
    lv_obj_t *scr = base_screen();
    s_scr[AXT_SCREEN_PAIRING] = scr;
    title(scr, "Vincular reloj");
    lv_obj_t *ico = mk_label(scr, LV_SYMBOL_BLUETOOTH, &lv_font_montserrat_48, COL_PERSIAN);
    lv_obj_align(ico, LV_ALIGN_TOP_MID, 0, 94);
    lv_obj_t *name = mk_label(scr, "axtarget watch", &lv_font_montserrat_28, COL_INK);
    lv_obj_align(name, LV_ALIGN_TOP_MID, 0, 158);
    s_settings_ssid = mk_label(scr, "Bluetooth: desconectado", &lv_font_montserrat_16, COL_MUTED);
    lv_obj_align(s_settings_ssid, LV_ALIGN_TOP_MID, 0, 202);
    s_settings_ip = mk_label(scr, "Wi-Fi: sin configurar", &lv_font_montserrat_16, COL_MUTED);
    lv_obj_align(s_settings_ip, LV_ALIGN_TOP_MID, 0, 226);
    s_settings_fp = mk_label(scr, "Huella: --", &lv_font_montserrat_16, COL_MUTED);
    lv_obj_align(s_settings_fp, LV_ALIGN_TOP_MID, 0, 250);
    lv_obj_t *hint = mk_label(scr, "Acerca el reloj al teléfono\npara vincularlo por Bluetooth.",
                              &lv_font_montserrat_16, COL_MUTED);
    lv_obj_set_width(hint, 278);
    lv_obj_set_style_text_align(hint, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(hint, LV_ALIGN_TOP_MID, 0, 286);
}

static void audio_test_event(lv_event_t *e)
{
    (void)e;
    if (s_cb.on_audio_test) s_cb.on_audio_test();
}

static void build_sound(void)
{
    lv_obj_t *scr = base_screen();
    s_scr[AXT_SCREEN_SOUND] = scr;
    title(scr, "Sonido");
    lv_obj_t *caption = mk_label(scr, "Rueda: volumen", &lv_font_montserrat_16, COL_MUTED);
    lv_obj_align(caption, LV_ALIGN_TOP_MID, 0, 92);
    lv_obj_t *ico = mk_label(scr, LV_SYMBOL_VOLUME_MAX, &lv_font_montserrat_28, COL_PERSIAN);
    lv_obj_align(ico, LV_ALIGN_TOP_MID, 0, 122);
    s_volume_slider = lv_slider_create(scr);
    lv_obj_set_width(s_volume_slider, 224);
    lv_obj_align(s_volume_slider, LV_ALIGN_TOP_MID, 0, 172);
    lv_slider_set_range(s_volume_slider, 0, 100);
    lv_slider_set_value(s_volume_slider, 70, LV_ANIM_OFF);
    lv_obj_set_style_bg_color(s_volume_slider, c(COL_PERSIAN), LV_PART_INDICATOR);
    lv_obj_add_event_cb(s_volume_slider, volume_cb, LV_EVENT_VALUE_CHANGED, NULL);
    lv_obj_t *voice = mk_label(scr, "Guía de voz activa", &lv_font_montserrat_16, COL_GREEN);
    lv_obj_align(voice, LV_ALIGN_TOP_MID, 0, 212);
    s_threshold_slider = lv_slider_create(scr);
    lv_obj_set_width(s_threshold_slider, 190);
    lv_obj_align(s_threshold_slider, LV_ALIGN_TOP_MID, 0, 248);
    lv_slider_set_range(s_threshold_slider, 50, 95);
    lv_slider_set_value(s_threshold_slider, 78, LV_ANIM_OFF);
    lv_obj_set_style_bg_color(s_threshold_slider, c(COL_PERSIAN), LV_PART_INDICATOR);
    lv_obj_add_event_cb(s_threshold_slider, threshold_cb, LV_EVENT_VALUE_CHANGED, NULL);
    lv_obj_t *test = lv_btn_create(scr); lv_obj_add_style(test, &s_style_btn, 0); lv_obj_set_size(test, 116, 34); lv_obj_align(test, LV_ALIGN_TOP_MID, 0, 292); lv_obj_add_event_cb(test, audio_test_event, LV_EVENT_CLICKED, NULL); lv_obj_t *test_label = mk_label(test, "Probar", &lv_font_montserrat_16, 0xFFFFFF); lv_obj_center(test_label);
}

static void brightness_value_event(lv_event_t *e)
{
    bright_cb(e);
    if (s_brightness_value) {
        char value[8];
        snprintf(value, sizeof(value), "%u%%", (unsigned)lv_slider_get_value(lv_event_get_target(e)));
        lv_label_set_text(s_brightness_value, value);
    }
}

static void brightness_step_event(lv_event_t *e)
{
    int delta = (int)(intptr_t)lv_event_get_user_data(e);
    int value = (int)lv_slider_get_value(s_bright_slider) + delta;
    if (value < 10) value = 10;
    if (value > 100) value = 100;
    lv_slider_set_value(s_bright_slider, value, LV_ANIM_OFF);
    if (s_brightness_value) { char text[8]; snprintf(text, sizeof(text), "%d%%", value); lv_label_set_text(s_brightness_value, text); }
    if (s_cb.on_brightness) s_cb.on_brightness((uint8_t)value);
}

static void build_brightness(void)
{
    lv_obj_t *scr = base_screen();
    s_scr[AXT_SCREEN_BRIGHTNESS] = scr;
    title(scr, "Brillo");
    lv_obj_t *sun = mk_label(scr, LV_SYMBOL_IMAGE, &lv_font_montserrat_28, COL_PERSIAN);
    lv_obj_align(sun, LV_ALIGN_TOP_MID, 0, 104);
    s_brightness_value = mk_label(scr, "60%", &lv_font_montserrat_48, COL_INK);
    lv_obj_align(s_brightness_value, LV_ALIGN_TOP_MID, 0, 146);
    s_bright_slider = lv_slider_create(scr);
    lv_obj_set_width(s_bright_slider, 214);
    lv_obj_align(s_bright_slider, LV_ALIGN_TOP_MID, 0, 220);
    lv_slider_set_range(s_bright_slider, 10, 100);
    lv_slider_set_value(s_bright_slider, 60, LV_ANIM_OFF);
    lv_obj_set_style_bg_color(s_bright_slider, c(COL_PERSIAN), LV_PART_INDICATOR);
    lv_obj_add_event_cb(s_bright_slider, brightness_value_event, LV_EVENT_VALUE_CHANGED, NULL);
    lv_obj_t *minus = lv_btn_create(scr); lv_obj_add_style(minus, &s_style_btn, 0); lv_obj_set_size(minus, 44, 38); lv_obj_align(minus, LV_ALIGN_TOP_MID, -76, 264); lv_obj_add_event_cb(minus, brightness_step_event, LV_EVENT_CLICKED, (void *)(intptr_t)-10); lv_obj_t *ml = mk_label(minus, "−", &lv_font_montserrat_16, 0xFFFFFF); lv_obj_center(ml);
    lv_obj_t *plus = lv_btn_create(scr); lv_obj_add_style(plus, &s_style_btn, 0); lv_obj_set_size(plus, 44, 38); lv_obj_align(plus, LV_ALIGN_TOP_MID, 76, 264); lv_obj_add_event_cb(plus, brightness_step_event, LV_EVENT_CLICKED, (void *)(intptr_t)10); lv_obj_t *pl = mk_label(plus, "+", &lv_font_montserrat_16, 0xFFFFFF); lv_obj_center(pl);
}

static void unlock_screen(lv_event_t *e)
{
    (void)e;
    axt_ui_toggle_display();
}

static void build_lock(void)
{
    lv_obj_t *scr = base_screen();
    s_scr[AXT_SCREEN_LOCK] = scr;
    s_lock_time = mk_label(scr, "--:--", &lv_font_montserrat_48, COL_INK);
    lv_obj_align(s_lock_time, LV_ALIGN_TOP_MID, 0, 142);
    s_lock_date = mk_label(scr, "Toca para despertar", &lv_font_montserrat_16, COL_MUTED);
    lv_obj_align(s_lock_date, LV_ALIGN_TOP_MID, 0, 222);
    lv_obj_t *wake = lv_btn_create(scr);
    lv_obj_remove_style_all(wake);
    lv_obj_set_size(wake, 240, 240);
    lv_obj_align(wake, LV_ALIGN_CENTER, 0, 0);
    lv_obj_set_style_bg_opa(wake, LV_OPA_TRANSP, 0);
    lv_obj_add_event_cb(wake, unlock_screen, LV_EVENT_CLICKED, NULL);
}

/* ---------- API ---------- */

esp_err_t axt_ui_init(const axt_ui_callbacks_t *callbacks)
{
    if (callbacks) s_cb = *callbacks;
    if (!axt_display_lock(1000)) return ESP_ERR_TIMEOUT;
    fonts_init();
    styles_init();
    build_home();
    build_menu();
    build_health();
    build_measuring();
    build_no_reading();
    build_protection();
    build_protection_paused();
    build_alert();
    build_help();
    build_help_status(AXT_SCREEN_HELP_SENDING, "Pedir ayuda", LV_SYMBOL_REFRESH, COL_PERSIAN, "Avisando al teléfono", "Mantén el reloj cerca del teléfono.", "Ver resultado", AXT_SCREEN_HELP_SENT);
    build_help_status(AXT_SCREEN_HELP_SENT, "Pedir ayuda", LV_SYMBOL_OK, COL_GREEN, "Teléfono notificado", "Tu aviso se envió correctamente.", "Inicio", AXT_SCREEN_HOME);
    build_help_status(AXT_SCREEN_OFFLINE, "Sin conexión", LV_SYMBOL_CLOSE, COL_GOLD, "No se pudo avisar", "Conecta el reloj al teléfono e inténtalo otra vez.", "Reintentar", AXT_SCREEN_HELP);
    build_voice_screens();
    build_settings();
    build_pairing();
    build_sound();
    build_brightness();
    build_time_settings();
    build_lock();

    lv_scr_load(s_scr[AXT_SCREEN_HOME]);
    s_current = AXT_SCREEN_HOME;
    s_previous = AXT_SCREEN_HOME;
    s_alert_return = AXT_SCREEN_HOME;
    axt_display_unlock();
    return ESP_OK;
}

static void fmt_date(int64_t epoch_s, int16_t tz_min, char *out, size_t len)
{
    static const char *const dow[] = {"Dom", "Lun", "Mar", "Mié", "Jue", "Vie", "Sáb"};
    static const char *const mon[] = {"ene", "feb", "mar", "abr", "may", "jun", "jul", "ago", "sep", "oct", "nov", "dic"};
    if (epoch_s < 100000) { if (len) out[0] = 0; return; }
    time_t local = (time_t)(epoch_s + (int64_t)tz_min * 60);
    struct tm tmv;
    if (gmtime_r(&local, &tmv) == NULL) { if (len) out[0] = 0; return; }
    snprintf(out, len, "%s %d %s", dow[tmv.tm_wday], tmv.tm_mday, mon[tmv.tm_mon]);
}

static void label_set_if_changed(lv_obj_t *label, const char *text)
{
    if (label && strcmp(lv_label_get_text(label), text) != 0) lv_label_set_text(label, text);
}

static void fmt_time(int64_t epoch_s, int16_t tz_min, char *out, size_t len)
{
    if (epoch_s < 100000) {
        snprintf(out, len, "--:--");
        return;
    }
    int64_t local = epoch_s + (int64_t)tz_min * 60;
    int hh = (int)((local / 3600) % 24);
    int mm = (int)((local / 60) % 60);
    snprintf(out, len, "%02d:%02d", hh, mm);
}

void axt_ui_update(const axt_ui_state_t *state)
{
    if (state == NULL) return;
    if (!axt_display_lock(200)) return;
    s_state = *state;

    char buf[64];
    if (s_time) {
        fmt_time(state->epoch_s, s_tz_min, buf, sizeof(buf));
        label_set_if_changed(s_time, buf);
    }
    if (s_date) {
        fmt_date(state->epoch_s, s_tz_min, buf, sizeof(buf));
        label_set_if_changed(s_date, buf);
    }
    if (s_lock_time) {
        fmt_time(state->epoch_s, s_tz_min, buf, sizeof(buf));
        label_set_if_changed(s_lock_time, buf);
    }
    if (s_lock_date) {
        fmt_date(state->epoch_s, s_tz_min, buf, sizeof(buf));
        if (buf[0] == 0) snprintf(buf, sizeof(buf), "Sincroniza desde el teléfono");
        else strncat(buf, " · toca para activar", sizeof(buf) - strlen(buf) - 1);
        label_set_if_changed(s_lock_date, buf);
    }
    if (s_adjust_time) {
        fmt_time(state->epoch_s, s_tz_min, buf, sizeof(buf));
        label_set_if_changed(s_adjust_time, buf);
    }
    if (s_batt) {
        snprintf(buf, sizeof(buf), "%s %u%%", state->battery > 60 ? LV_SYMBOL_BATTERY_FULL :
                 state->battery > 30 ? LV_SYMBOL_BATTERY_2 : LV_SYMBOL_BATTERY_1,
                 (unsigned)state->battery);
        label_set_if_changed(s_batt, buf);
    }
    if (s_conn) {
        label_set_if_changed(s_conn, LV_SYMBOL_BLUETOOTH);
        lv_obj_set_style_text_color(s_conn, c(state->ble ? COL_PERSIAN : COL_MUTED), 0);
    }
    if (s_home_bpm) {
        if (state->bpm > 0) snprintf(buf, sizeof(buf), "%d", state->bpm);
        else snprintf(buf, sizeof(buf), "--");
        label_set_if_changed(s_home_bpm, buf);
    }
    if (s_home_spo2) {
        if (state->spo2 > 0) snprintf(buf, sizeof(buf), "%d", state->spo2);
        else snprintf(buf, sizeof(buf), "--");
        label_set_if_changed(s_home_spo2, buf);
    }
    if (s_pill_text) {
        label_set_if_changed(s_pill_text, state->monitoring ? "Protección activa" : "Protección pausada");
    }
    if (s_pill) {
        lv_obj_set_style_bg_color(s_pill, c(state->monitoring ? COL_GREEN : COL_GOLD), 0);
    }
    if (s_pill_text) {
        lv_obj_set_style_text_color(s_pill_text, c(state->monitoring ? 0xFFFFFF : COL_INK), 0);
    }
    if (s_home_voice) {
        if (!state->voice_enabled) {
            label_set_if_changed(s_home_voice, "voz: desactivada");
        } else {
            snprintf(buf, sizeof(buf), "voz: %s %u%%", axt_voice_class_name(state->voice_cls),
                     (unsigned)(state->voice_conf / 10));
            label_set_if_changed(s_home_voice, buf);
        }
    }
    if (s_health_bpm) {
        if (state->bpm > 0) snprintf(buf, sizeof(buf), "%d", state->bpm);
        else snprintf(buf, sizeof(buf), "--");
        label_set_if_changed(s_health_bpm, buf);
    }
    if (s_health_spo2) {
        if (state->spo2 > 0) snprintf(buf, sizeof(buf), "SpO₂ %d%%", state->spo2);
        else snprintf(buf, sizeof(buf), "SpO₂ --%%");
        label_set_if_changed(s_health_spo2, buf);
    }
    if (s_health_quality) {
        snprintf(buf, sizeof(buf), "Calidad %u%% · sensor %s", (unsigned)state->quality,
                 state->sensor_ok ? "OK" : "sin respuesta");
        label_set_if_changed(s_health_quality, buf);
    }
    if (s_chart && s_current == AXT_SCREEN_HEALTH && state->bpm > 0) {
        lv_chart_set_next_value(s_chart, s_chart_series, state->bpm);
    }
    if (s_fall_count) {
        snprintf(buf, sizeof(buf), "%lu", (unsigned long)state->fall_count);
        label_set_if_changed(s_fall_count, buf);
    }
    if (s_events_title) {
        snprintf(buf, sizeof(buf), "Últimos eventos · IMU %s%s", state->imu_ok ? "OK" : "sin respuesta",
                 state->fall_busy ? " · analizando" : "");
        label_set_if_changed(s_events_title, buf);
    }
    for (int i = 0; i < 2; i++) {
        const bool detector_active = state->monitoring && state->fall_enabled && state->imu_ok;
        if (s_protection_status[i]) {
            label_set_if_changed(s_protection_status[i], detector_active ? "Detección activa" : "Detección inactiva");
            lv_obj_set_style_text_color(s_protection_status[i], c(detector_active ? COL_GREEN : COL_GOLD), 0);
        }
        if (s_protection_sensor[i]) {
            if (state->imu_ok) snprintf(buf, sizeof(buf), "IMU: OK · %ld mg", (long)state->imu_magnitude_mg);
            else snprintf(buf, sizeof(buf), "IMU: sin respuesta");
            label_set_if_changed(s_protection_sensor[i], buf);
        }
        if (s_protection_phase[i]) {
            const char *phase = !state->fall_enabled ? "desactivado" :
                                !state->monitoring ? "pausado" :
                                state->fall_phase ? state->fall_phase : "inicializando";
            snprintf(buf, sizeof(buf), "Fase: %s · final: %.0f°", phase,
                     (double)state->fall_rotation_deg);
            label_set_if_changed(s_protection_phase[i], buf);
        }
        if (s_protection_base[i]) {
            if (state->imu_reference_ready) {
                snprintf(buf, sizeof(buf), "Base inicial lista · ángulo actual: %.0f°",
                         (double)state->imu_reference_angle_deg);
            } else {
                snprintf(buf, sizeof(buf), "Base inicial: capturando postura");
            }
            label_set_if_changed(s_protection_base[i], buf);
        }
    }
    if (s_monitor_switch) {
        if (state->monitoring) lv_obj_add_state(s_monitor_switch, LV_STATE_CHECKED);
        else lv_obj_clear_state(s_monitor_switch, LV_STATE_CHECKED);
    }
    if (s_fall_switch) {
        if (state->fall_enabled) lv_obj_add_state(s_fall_switch, LV_STATE_CHECKED);
        else lv_obj_clear_state(s_fall_switch, LV_STATE_CHECKED);
    }
    if (s_voice_switch) {
        if (state->voice_enabled) lv_obj_add_state(s_voice_switch, LV_STATE_CHECKED);
        else lv_obj_clear_state(s_voice_switch, LV_STATE_CHECKED);
    }
    for (int i = 0; i < 3; i++) {
        axt_event_t ev;
        if (s_event_labels[i] && axt_events_get(i, &ev)) {
            snprintf(buf, sizeof(buf), "%s · %02d:%02d", axt_event_type_name(ev.type),
                     (int)((ev.epoch_s / 3600) % 24), (int)((ev.epoch_s / 60) % 60));
            label_set_if_changed(s_event_labels[i], buf);
        }
    }
    if (s_settings_ssid) label_set_if_changed(s_settings_ssid, state->ble ? "Bluetooth: conectado" : "Bluetooth: desconectado");
    if (s_settings_ip) {
        snprintf(buf, sizeof(buf), "IP: %s", state->net_ip[0] ? state->net_ip : "sin conexión");
        label_set_if_changed(s_settings_ip, buf);
    }
    if (s_settings_fp) {
        snprintf(buf, sizeof(buf), "Huella: %s…", state->fingerprint);
        label_set_if_changed(s_settings_fp, buf);
    }
    if (!s_alert_visible && s_current != AXT_SCREEN_LOCK && lv_disp_get_inactive_time(NULL) >= 60000) {
        if (s_locked_brightness < 30) s_locked_brightness = 70;
        axt_backlight_set(0);
        s_previous = s_current;
        s_display_off = true;
        load_screen(AXT_SCREEN_LOCK);
    }
    axt_display_unlock();
}

void axt_ui_show_screen(axt_screen_t screen)
{
    if (screen >= AXT_SCREEN_COUNT || s_scr[screen] == NULL) return;
    if (screen == AXT_SCREEN_ALERT) {
        axt_ui_show_alert();
        return;
    }
    if (!axt_display_lock(500)) return;
    if (screen != s_current) s_previous = s_current;
    if (screen == AXT_SCREEN_LOCK) {
        s_locked_brightness = axt_display_brightness();
        if (s_locked_brightness < 30) s_locked_brightness = 70;
        s_display_off = true;
        axt_backlight_set(0);
    } else {
        s_display_off = false;
    }
    load_screen(screen);
    axt_display_unlock();
}

void axt_ui_toggle_display(void)
{
    if (!axt_display_lock(300)) return;
    if (s_display_off) {
        s_display_off = false;
        if (s_current == AXT_SCREEN_LOCK) {
            axt_screen_t target = s_previous;
            if (target == AXT_SCREEN_LOCK || target == AXT_SCREEN_ALERT ||
                target >= AXT_SCREEN_COUNT) target = AXT_SCREEN_HOME;
            load_screen(target);
        }
        axt_backlight_set(s_locked_brightness >= 10 ? s_locked_brightness : 60);
    } else {
        const uint8_t brightness = axt_display_brightness();
        if (brightness >= 10) s_locked_brightness = brightness;
        if (s_locked_brightness < 10) s_locked_brightness = 60;
        if (!s_alert_visible && s_current != AXT_SCREEN_LOCK) {
            s_previous = s_current;
            load_screen(AXT_SCREEN_LOCK);
        }
        s_display_off = true;
        axt_backlight_set(0);
    }
    axt_display_unlock();
}

void axt_ui_show_alert(void)
{
    if (!axt_display_lock(500)) return;
    lv_indev_t *indev = lv_indev_get_act();
    if (indev) s_last_touch_indev = indev;
    if (s_last_touch_indev) lv_indev_wait_release(s_last_touch_indev);
    s_alert_return = s_current;
    s_countdown = 20;
    s_alert_visible = true;
    s_display_off = false;
    if (s_alert_count) lv_label_set_text(s_alert_count, "20");
    if (s_alert_hint) lv_label_set_text(s_alert_hint, "Se avisará a tus contactos");
    if (s_alert_timer) lv_timer_resume(s_alert_timer);
    axt_backlight_set(s_locked_brightness > 40 ? s_locked_brightness : 70);
    lv_scr_load(s_scr[AXT_SCREEN_ALERT]);
    s_current = AXT_SCREEN_ALERT;
    axt_display_unlock();
}

void axt_ui_hide_alert(void)
{
    axt_screen_t target = s_alert_return;
    if (target == AXT_SCREEN_ALERT || target >= AXT_SCREEN_COUNT) target = AXT_SCREEN_HOME;
    if (!axt_display_lock(500)) return;
    if (s_last_touch_indev) lv_indev_wait_release(s_last_touch_indev);
    s_alert_visible = false;
    if (s_alert_timer) lv_timer_pause(s_alert_timer);
    lv_scr_load(s_scr[target]);
    s_current = target;
    s_display_off = target == AXT_SCREEN_LOCK;
    axt_backlight_set(target == AXT_SCREEN_LOCK ? 0 : s_locked_brightness);
    s_previous = AXT_SCREEN_HOME;
    axt_display_unlock();
}

bool axt_ui_alert_visible(void) { return s_alert_visible; }
uint32_t axt_ui_countdown(void) { return s_countdown; }

void axt_ui_set_settings(const void *settings)
{
    const axt_settings_t *st = (const axt_settings_t *)settings;
    if (st == NULL) return;
    if (!axt_display_lock(300)) return;
    s_tz_min = st->tz_offset_min;
    s_locked_brightness = st->brightness > 100 ? 100 : st->brightness;
    if (s_bright_slider) lv_slider_set_value(s_bright_slider, st->brightness, LV_ANIM_OFF);
    if (s_brightness_value) { char b[8]; snprintf(b, sizeof(b), "%u%%", (unsigned)st->brightness); lv_label_set_text(s_brightness_value, b); }
    if (s_volume_slider) lv_slider_set_value(s_volume_slider, st->volume, LV_ANIM_OFF);
    if (s_threshold_slider) lv_slider_set_value(s_threshold_slider, st->voice_threshold, LV_ANIM_OFF);
    if (s_settings_tz) {
        char buf[24];
        snprintf(buf, sizeof(buf), "UTC%+d:%02d", st->tz_offset_min / 60, abs(st->tz_offset_min % 60));
        lv_label_set_text(s_settings_tz, buf);
    }
    if (s_settings_ssid) {
        char buf[48];
        snprintf(buf, sizeof(buf), "Wi-Fi: %s", st->wifi_ssid[0] ? st->wifi_ssid : "sin configurar");
        lv_label_set_text(s_settings_ssid, buf);
    }
    axt_display_unlock();
}
