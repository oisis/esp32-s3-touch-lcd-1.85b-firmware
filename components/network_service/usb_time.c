/* The USB port stays the secondary console: log output does not go through the
 * driver installed here, which only receives. Nothing but time lines is read. */
#include "usb_time.h"
#include "time_line.h"
#include "wifi_manager.h"
#include "driver/usb_serial_jtag.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <stdio.h>

static const char *TAG="usb_time";

static void usb_time_reader(void *arg)
{
    (void)arg;
    time_line_t line={0};
    char bytes[64];
    /* Input that waited for the application to start carries an old time. */
    while (usb_serial_jtag_read_bytes(bytes,sizeof(bytes),pdMS_TO_TICKS(50))>0) {}
    for (;;) {
        const int count=usb_serial_jtag_read_bytes(bytes,sizeof(bytes),portMAX_DELAY);
        const int64_t received_us=esp_timer_get_time();
        for (int i=0;i<count;++i) {
            int64_t unix_ms;
            switch (time_line_push(&line,bytes[i],&unix_ms)) {
            case TIME_LINE_VALID: wifi_manager_set_computer_time(unix_ms,received_us); break;
            case TIME_LINE_INVALID: printf("TIME INVALID\n"); break;
            case TIME_LINE_NONE: break;
            }
        }
    }
}

bool usb_time_start(void)
{
    usb_serial_jtag_driver_config_t config={.tx_buffer_size=64,.rx_buffer_size=256};
    const esp_err_t result=usb_serial_jtag_driver_install(&config);
    if (result!=ESP_OK) {
        ESP_LOGW(TAG,"USB driver unavailable: %s",esp_err_to_name(result));
        return false;
    }
    if (xTaskCreate(usb_time_reader,"usb_time",3072,NULL,2,NULL)==pdPASS) return true;
    usb_serial_jtag_driver_uninstall();
    return false;
}
