idf_component_register(
    SRCS "main.c"
    INCLUDE_DIRS "."
REQUIRES axt_board axt_display axt_touch axt_falldet axt_motion axt_max30102
         axt_storage axt_events axt_ble axt_audio axt_voice axt_net axt_ui
)

# Imagen SPIFFS opcional para el modelo de voz (partición "storage", 1 MB).
# Copia tools/voice_model/build/model.bin como data/voice_model.bin y vuelve a
# compilar. No usar FLASH_IN_PROJECT: la partición también guarda el historial
# de eventos y no debe borrarse en cada `idf.py flash`.
if(EXISTS "${CMAKE_CURRENT_LIST_DIR}/../data")
    spiffs_create_partition_image(storage ../data)
endif()
