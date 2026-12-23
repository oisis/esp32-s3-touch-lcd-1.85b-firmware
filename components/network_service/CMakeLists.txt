# Modified from the Waveshare factory application; see NOTICE.
idf_component_register(
    SRCS "wifi_manager.c" "wifi_credentials.c" "wifi_rules.c" "time_line.c" "usb_time.c" "regions.c"
    INCLUDE_DIRS "."
    REQUIRES esp_wifi esp_event esp_netif nvs_flash esp_timer esp32_s3_touch_lcd_1_85B
    PRIV_REQUIRES esp_driver_usb_serial_jtag
)
