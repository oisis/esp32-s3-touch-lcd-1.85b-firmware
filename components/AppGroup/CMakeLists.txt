idf_component_register(SRCS "AppGroup.cpp" "assets/img_app_diagnostics.c"
         "assets/img_app_games.c" "assets/img_app_multimedia.c"
    INCLUDE_DIRS "." REQUIRES app_support)
target_compile_options(${COMPONENT_LIB} PRIVATE -Wno-missing-field-initializers)
