idf_component_register(SRCS "Remote.cpp" "media_remote.c" "ams_parse.c" "assets/img_app_remote.c"
    INCLUDE_DIRS "." REQUIRES app_support PRIV_REQUIRES bt Battery esp_timer)
target_compile_options(${COMPONENT_LIB} PRIVATE -Wno-missing-field-initializers)
