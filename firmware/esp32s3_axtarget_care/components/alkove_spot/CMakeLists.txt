idf_component_register(
    SRCS "alkove_spot_component.c"
    INCLUDE_DIRS "include"
    PRIV_REQUIRES espressif__esp-nn
)

add_prebuilt_library(alkove_spot_esp "lib/libalkove_spot_esp.a"
    PRIV_REQUIRES espressif__esp-nn pthread newlib)
target_link_libraries(${COMPONENT_LIB} INTERFACE alkove_spot_esp)
