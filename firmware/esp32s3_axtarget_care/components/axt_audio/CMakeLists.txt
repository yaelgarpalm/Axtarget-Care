idf_component_register(
    SRCS "axt_audio.c"
    INCLUDE_DIRS "include"
    REQUIRES driver esp_driver_i2s esp_driver_gpio
)
