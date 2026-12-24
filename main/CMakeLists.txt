# Modified from the Waveshare factory application; see NOTICE.
idf_component_register(SRCS "main.cpp" "standby.cpp" "power.cpp" INCLUDE_DIRS "."
    REQUIRES esp32_s3_touch_lcd_1_85B brookesia_core Settings DrawingBoard
             Photos Weather Music Sensor Games MicTest ButtonTest DisplayTest
             VideoPlayer APP_chipmunk2d network_service Battery LuckyWheel Watch esp_timer app_support AppGroup Assistant Remote usb_disk esp_pm esp_wifi tailscale_service)
target_compile_options(${COMPONENT_LIB} PRIVATE -Wno-missing-field-initializers)
