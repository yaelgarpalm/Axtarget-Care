idf_component_register(
    SRCS "axt_board.c" "axt_i2c.c" "axt_tca9554.c" "axt_battery.c" "axt_rtc.c" "axt_power.c"
    INCLUDE_DIRS "include"
    PRIV_INCLUDE_DIRS "."
    REQUIRES driver esp_adc
)
