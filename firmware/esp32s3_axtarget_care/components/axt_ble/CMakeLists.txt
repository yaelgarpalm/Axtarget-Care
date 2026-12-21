idf_component_register(
    SRCS "axt_ble.c" "axt_ble_proto.c"
    INCLUDE_DIRS "include"
    REQUIRES bt axt_board axt_events axt_storage axt_max30102 axt_falldet
)
