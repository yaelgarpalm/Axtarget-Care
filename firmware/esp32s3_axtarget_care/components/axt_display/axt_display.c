/*
 * Pantalla SPD2010 por QSPI y puerto LVGL 8.3.
 *
 * Parámetros tomados del ejemplo ESP-IDF oficial de Waveshare:
 *   SPI2_HOST, modo 0, 80 MHz, comandos de 32 bits, parámetros de 8 bits,
 *   modo quad, CS en GPIO21, reset por EXIO2, espejo horizontal activo.
 */
#include "axt_display.h"

#include <string.h>
#include "axt_board.h"
#include "axt_touch.h"
#include "esp_lcd_panel_io.h"
#include "esp_lcd_panel_ops.h"
#include "esp_lcd_panel_vendor.h"
#include "esp_lcd_spd2010.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

#define LCD_HOST            SPI2_HOST
#define LCD_PCLK_HZ         (80 * 1000 * 1000)
#define LCD_CMD_BITS        32
#define LCD_PARAM_BITS      8
#define LCD_BUF_LINES       4
#define LCD_BUF_PIXELS      (AXT_LCD_H_RES * LCD_BUF_LINES)
#define LVGL_TICK_MS        2
#define LVGL_TASK_STACK     8192
#define LVGL_TASK_PRIO      4

static const char *TAG = "axt_display";
static esp_lcd_panel_handle_t s_panel;
static SemaphoreHandle_t s_flush_done;
static SemaphoreHandle_t s_lock;
static lv_disp_draw_buf_t s_draw_buf;
static lv_disp_drv_t s_disp_drv;
static lv_disp_t *s_disp;
static lv_coord_t s_touch_x;
static lv_coord_t s_touch_y;
static bool s_touch_pressed;
static bool s_touch_release_valid;
static int64_t s_touch_release_us;

static bool on_color_trans_done(esp_lcd_panel_io_handle_t io, esp_lcd_panel_io_event_data_t *edata,
                                void *user_ctx)
{
    (void)io;
    (void)edata;
    (void)user_ctx;
    BaseType_t woken = pdFALSE;
    xSemaphoreGiveFromISR(s_flush_done, &woken);
    return woken == pdTRUE;
}

static void swap_color_bytes(lv_color_t *buf, lv_coord_t w, lv_coord_t h)
{
#if LV_COLOR_DEPTH == 16
    uint16_t *px = (uint16_t *)buf;
    const uint32_t n = (uint32_t)w * (uint32_t)h;
    for (uint32_t i = 0; i < n; i++) {
        px[i] = (uint16_t)((px[i] << 8) | (px[i] >> 8));
    }
#else
    (void)buf; (void)w; (void)h;
#endif
}

static void lvgl_flush_cb(lv_disp_drv_t *drv, const lv_area_t *area, lv_color_t *color_map)
{
    esp_lcd_panel_handle_t panel = (esp_lcd_panel_handle_t)drv->user_data;
    swap_color_bytes(color_map, lv_area_get_width(area), lv_area_get_height(area));
    esp_err_t err = esp_lcd_panel_draw_bitmap(panel, area->x1, area->y1,
                                               area->x2 + 1, area->y2 + 1, color_map);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "fallo de transferencia QSPI: %s", esp_err_to_name(err));
        lv_disp_flush_ready(drv);
        return;
    }
    /* No se reutiliza el buffer hasta que el DMA termine. */
    if (xSemaphoreTake(s_flush_done, pdMS_TO_TICKS(1000)) != pdTRUE) {
        ESP_LOGE(TAG, "timeout esperando DMA de pantalla");
        return;
    }
    lv_disp_flush_ready(drv);
}

static void lvgl_rounder_cb(lv_disp_drv_t *drv, lv_area_t *area)
{
    (void)drv;
    area->x1 = (area->x1 >> 2) << 2;
    area->x2 = ((area->x2 >> 2) << 2) + 3;
}

static void lvgl_touch_cb(lv_indev_drv_t *drv, lv_indev_data_t *data)
{
    (void)drv;
    axt_touch_point_t points[AXT_TOUCH_MAX_POINTS] = {0};
    const uint8_t count = axt_touch_read(points, AXT_TOUCH_MAX_POINTS);
    const bool touched = count > 0 && points[0].x < AXT_LCD_H_RES && points[0].y < AXT_LCD_V_RES;
    const int64_t now_us = esp_timer_get_time();
    if (touched && !s_touch_pressed && s_touch_release_valid &&
        now_us - s_touch_release_us < 150000) {
        data->point.x = s_touch_x;
        data->point.y = s_touch_y;
        data->state = LV_INDEV_STATE_REL;
        return;
    }
    if (touched) {
        s_touch_pressed = true;
        data->point.x = points[0].x;
        data->point.y = points[0].y;
        s_touch_x = data->point.x;
        s_touch_y = data->point.y;
        data->state = LV_INDEV_STATE_PR;
    } else {
        if (s_touch_pressed) {
            s_touch_pressed = false;
            s_touch_release_us = now_us;
            s_touch_release_valid = true;
        }
        data->point.x = s_touch_x;
        data->point.y = s_touch_y;
        data->state = LV_INDEV_STATE_REL;
    }
}

static void lvgl_tick_cb(void *arg)
{
    (void)arg;
    lv_tick_inc(LVGL_TICK_MS);
}

static void lvgl_task(void *arg)
{
    (void)arg;
    for (;;) {
        if (axt_display_lock(10)) {
            lv_timer_handler();
            axt_display_unlock();
        }
        vTaskDelay(pdMS_TO_TICKS(5));
    }
}

static esp_err_t panel_init(void)
{
    spi_bus_config_t bus = {
        .sclk_io_num = AXT_LCD_SCK_GPIO,
        .data0_io_num = AXT_LCD_D0_GPIO,
        .data1_io_num = AXT_LCD_D1_GPIO,
        .data2_io_num = AXT_LCD_D2_GPIO,
        .data3_io_num = AXT_LCD_D3_GPIO,
        .max_transfer_sz = AXT_LCD_H_RES * LCD_BUF_LINES * sizeof(uint16_t) + 64,
    };
    esp_err_t err = spi_bus_initialize(LCD_HOST, &bus, SPI_DMA_CH_AUTO);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "spi_bus_initialize: %s", esp_err_to_name(err));
        return err;
    }

    esp_lcd_panel_io_spi_config_t io_cfg = {
        .cs_gpio_num = AXT_LCD_CS_GPIO,
        .dc_gpio_num = -1,
        .spi_mode = 0,
        .pclk_hz = LCD_PCLK_HZ,
        .trans_queue_depth = 10,
        .on_color_trans_done = on_color_trans_done,
        .user_ctx = NULL,
        .lcd_cmd_bits = LCD_CMD_BITS,
        .lcd_param_bits = LCD_PARAM_BITS,
        .flags = {.quad_mode = true},
    };
    esp_lcd_panel_io_handle_t io = NULL;
    err = esp_lcd_new_panel_io_spi((esp_lcd_spi_bus_handle_t)LCD_HOST, &io_cfg, &io);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "esp_lcd_new_panel_io_spi: %s", esp_err_to_name(err));
        return err;
    }

    spd2010_vendor_config_t vendor = {.flags = {.use_qspi_interface = 1}};
    esp_lcd_panel_dev_config_t panel_cfg = {
        .reset_gpio_num = -1,   /* el reset va por EXIO2 */
        .rgb_ele_order = LCD_RGB_ELEMENT_ORDER_RGB,
        .bits_per_pixel = 16,
        .flags = {.reset_active_high = 0},
        .vendor_config = &vendor,
    };
    err = esp_lcd_new_panel_spd2010(io, &panel_cfg, &s_panel);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "esp_lcd_new_panel_spd2010: %s", esp_err_to_name(err));
        return err;
    }

    esp_lcd_panel_reset(s_panel);
    err = esp_lcd_panel_init(s_panel);
    if (err != ESP_OK) return err;
    esp_lcd_panel_mirror(s_panel, false, false);
    esp_lcd_panel_disp_on_off(s_panel, true);
    ESP_LOGI(TAG, "Panel SPD2010 %dx%d listo", AXT_LCD_H_RES, AXT_LCD_V_RES);
    return ESP_OK;
}

esp_err_t axt_display_init(void)
{
    s_flush_done = xSemaphoreCreateBinary();
    s_lock = xSemaphoreCreateRecursiveMutex();
    if (s_flush_done == NULL || s_lock == NULL) return ESP_ERR_NO_MEM;

    esp_err_t err = panel_init();
    if (err != ESP_OK) return err;

    lv_init();

    lv_color_t *buf1 = heap_caps_malloc(LCD_BUF_PIXELS * sizeof(lv_color_t), MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA);
    lv_color_t *buf2 = heap_caps_malloc(LCD_BUF_PIXELS * sizeof(lv_color_t), MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA);
    if (buf1 == NULL || buf2 == NULL) {
        ESP_LOGE(TAG, "Sin memoria PSRAM para los búferes de LVGL");
        return ESP_ERR_NO_MEM;
    }
    lv_disp_draw_buf_init(&s_draw_buf, buf1, buf2, LCD_BUF_PIXELS);

    lv_disp_drv_init(&s_disp_drv);
    s_disp_drv.hor_res = AXT_LCD_H_RES;
    s_disp_drv.ver_res = AXT_LCD_V_RES;
    s_disp_drv.flush_cb = lvgl_flush_cb;
    s_disp_drv.rounder_cb = lvgl_rounder_cb;
    s_disp_drv.draw_buf = &s_draw_buf;
    s_disp_drv.user_data = s_panel;
    s_disp = lv_disp_drv_register(&s_disp_drv);

    static lv_indev_drv_t indev_drv;
    lv_indev_drv_init(&indev_drv);
    indev_drv.type = LV_INDEV_TYPE_POINTER;
    indev_drv.disp = s_disp;
    indev_drv.read_cb = lvgl_touch_cb;
    lv_indev_drv_register(&indev_drv);

    const esp_timer_create_args_t tick_args = {
        .callback = lvgl_tick_cb,
        .name = "lvgl_tick",
    };
    esp_timer_handle_t tick_timer = NULL;
    ESP_ERROR_CHECK(esp_timer_create(&tick_args, &tick_timer));
    ESP_ERROR_CHECK(esp_timer_start_periodic(tick_timer, LVGL_TICK_MS * 1000));

    BaseType_t ok = xTaskCreatePinnedToCore(lvgl_task, "axt_lvgl", LVGL_TASK_STACK, NULL,
                                            LVGL_TASK_PRIO, NULL, 0);
    if (ok != pdPASS) return ESP_ERR_NO_MEM;
    return ESP_OK;
}

bool axt_display_lock(uint32_t timeout_ms)
{
    if (s_lock == NULL) return false;
    return xSemaphoreTakeRecursive(s_lock, pdMS_TO_TICKS(timeout_ms)) == pdTRUE;
}

void axt_display_unlock(void)
{
    if (s_lock != NULL) xSemaphoreGiveRecursive(s_lock);
}

void axt_display_set_brightness(uint8_t percent)
{
    axt_backlight_set(percent);
}

uint8_t axt_display_brightness(void)
{
    return axt_backlight_get();
}
