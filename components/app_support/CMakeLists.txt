# Modified from the Waveshare factory application; see NOTICE.
idf_component_register(SRCS "media_files.c" "ui_text.c" "assets_storage.cpp" "wallpaper.cpp" "wallpaper_rules.c" "standby_rules.c" "eyes.c"
         "fonts/ui_font_12.c" "fonts/ui_font_14.c" "fonts/ui_font_16.c" "fonts/ui_font_18.c"
         "fonts/ui_font_20.c" "fonts/ui_font_22.c" "fonts/ui_font_24.c" "fonts/ui_font_cjk_16.c"
    INCLUDE_DIRS "." REQUIRES bsp_extra brookesia_core lvgl esp32_s3_touch_lcd_1_85B
    PRIV_REQUIRES spiffs nvs_flash esp_timer)
