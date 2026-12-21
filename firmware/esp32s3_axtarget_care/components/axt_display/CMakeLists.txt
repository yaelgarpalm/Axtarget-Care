idf_component_register(
    SRCS "axt_display.c" "esp_lcd_spd2010/esp_lcd_spd2010.c"
    INCLUDE_DIRS "include" "esp_lcd_spd2010"
    REQUIRES driver esp_lcd axt_board axt_touch lvgl
)
