idf_component_register(
    SRCS "usb_disk.c" "usb_disk_rules.c"
    INCLUDE_DIRS "."
    REQUIRES esp_common
    PRIV_REQUIRES app_support lvgl esp32_s3_touch_lcd_1_85B esp_tinyusb usb
                  esp_driver_usb_serial_jtag sdmmc esp_system
)
