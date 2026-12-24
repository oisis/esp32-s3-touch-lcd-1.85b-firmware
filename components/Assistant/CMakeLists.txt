idf_component_register(SRCS "Assistant.cpp" "local_ai.cpp"
                       INCLUDE_DIRS "." REQUIRES bsp_extra app_support brookesia_core)
target_compile_options(${COMPONENT_LIB} PRIVATE -Wno-missing-field-initializers)
