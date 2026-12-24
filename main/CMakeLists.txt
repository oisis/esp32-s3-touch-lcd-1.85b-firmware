# Modified from the Waveshare factory application; see NOTICE.
idf_component_register(SRCS "main.cpp" "screen_idle.cpp" INCLUDE_DIRS "."
    REQUIRES esp32_s3_touch_lcd_1_85B brookesia_core Settings DrawingBoard
             Photos Weather Music Sensor Games MicTest ButtonTest DisplayTest
             VideoPlayer APP_chipmunk2d network_service Battery LuckyWheel Watch esp_timer app_support AppGroup Remote usb_disk)
target_compile_options(${COMPONENT_LIB} PRIVATE -Wno-missing-field-initializers)
