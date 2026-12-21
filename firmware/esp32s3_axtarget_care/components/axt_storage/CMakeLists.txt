idf_component_register(
    SRCS "axt_storage.c"
    INCLUDE_DIRS "include"
    REQUIRES nvs_flash spiffs esp_hw_support
)
