idf_component_register(
    SRCS "axt_ui.c" "assets/logo.c"
    INCLUDE_DIRS "include"
    REQUIRES lvgl axt_display axt_board axt_storage axt_events axt_voice
    EMBED_FILES "assets/montserrat_medium.ttf"
)
