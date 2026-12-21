idf_component_register(
    SRCS "axt_voice.c" "axt_voice_gate.c"
    INCLUDE_DIRS "include"
    REQUIRES axt_audio esp_timer alkove_spot esp_partition spi_flash
)
