// Modified from the Waveshare factory application; see NOTICE.
#pragma once
#include "bsp/esp-bsp.h"
#include "qmi8658.h"
#include "sd_protocol_types.h"
#include <time.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    esp_err_t i2c, display, touch;
    esp_err_t button, audio, rtc, imu, sdcard, wifi, battery;
} bsp_init_status_t;

/* Call once from app_main before starting APPs. Required display errors are
 * returned; optional peripheral failures are logged and stored in status.
 * usb_disk: the card is not mounted but lent out raw, and Wi-Fi stays off. */
esp_err_t bsp_init(bool usb_disk);
const bsp_init_status_t *bsp_get_init_status(void);

lv_display_t *bsp_display_get(void);
esp_lcd_touch_handle_t bsp_touch_get_handle(void);
esp_err_t bsp_user_button_init(void);
/* Debounced edges of BOOT; the callback runs in the esp_timer task. */
typedef void (*bsp_button_cb_t)(bool pressed);
void bsp_user_button_set_callback(bsp_button_cb_t callback);
/* Stops the button's 5 ms timer while the chip may sleep. Any task, not an interrupt. */
void bsp_user_button_sleep(bool sleep);

typedef enum {
    BSP_BUTTON_ID_BOOT,
} bsp_button_id_t;
/* Normalized physical state: BOOT GPIO0 is active-low. */
esp_err_t bsp_button_get_pressed(bsp_button_id_t button, bool *pressed);

/* The RTC calendar holds UTC. */
typedef struct {
    uint16_t year;
    uint8_t month, day, hour, minute, second, weekday;
} bsp_sensor_datetime_t;

typedef struct {
    float accel_x, accel_y, accel_z; /* g */
    float gyro_x, gyro_y, gyro_z;    /* degrees/second */
    float temperature_c;
} bsp_imu_data_t;
esp_err_t bsp_rtc_init(void);
/* Fails until bsp_rtc_set_datetime() has marked the calendar in the RTC RAM byte as UTC. */
esp_err_t bsp_rtc_get_datetime(bsp_sensor_datetime_t *datetime);
esp_err_t bsp_rtc_set_datetime(const bsp_sensor_datetime_t *datetime);
/* Unix time of a calendar returned by bsp_rtc_get_datetime(). */
time_t bsp_rtc_to_epoch(const bsp_sensor_datetime_t *utc);
esp_err_t bsp_imu_init(void);
/* Off after init. Turn on while an APP is in front; readings need about 200 ms to start. */
esp_err_t bsp_imu_set_active(bool active);
esp_err_t bsp_imu_get_data(bsp_imu_data_t *data);
/* Wake on motion: the sensor only watches for movement, and gives no readings meanwhile. Ending it
 * brings back what bsp_imu_set_active() last asked for. */
esp_err_t bsp_imu_wake_on_motion(bool enable);
/* True once for movement since the last call; only during wake on motion. */
bool bsp_imu_motion(void);
/* Stops the sensor and its oscillator until the next start of the board. */
void bsp_imu_power_down(void);
/* The original gravity game uses the same BSP-owned QMI8658 handle.
 * Its acceleration unit remains m/s²; do not reconfigure or delete the handle. */
qmi8658_dev_t *bsp_imu_get_handle(void);

typedef struct {
    bool present, initialized;
    uint16_t voltage_mv, percent, remaining_mah, full_mah, design_mah, cycles;
    int16_t current_ma, average_current_ma; /* Positive: charge; negative: discharge. */
    float temperature_c; /* Gauge-reported battery temperature, not ambient. */
    uint16_t battery_status, operation_status;
} bsp_battery_data_t;
/* Verify/apply the factory 3.7 V / 500 mAh cell profile once before sampling.
 * Matching parameters and learned full-charge capacity are preserved. */
esp_err_t bsp_battery_init(void);
/* On failure, *data is unchanged. Check present/initialized before using values. */
esp_err_t bsp_battery_get_data(bsp_battery_data_t *data);

typedef struct {
    bool mounted;
    uint64_t capacity_bytes, total_bytes, free_bytes;
} bsp_sdcard_info_t;
esp_err_t bsp_sdcard_mount(void);
/* Active APPs acquire/release a lease so Settings cannot unmount an in-use card. */
esp_err_t bsp_sdcard_acquire(void);
void bsp_sdcard_release(void);
bool bsp_sdcard_in_use(void);
/* Opens the card without a filesystem, for a USB disk. Fails while the card is mounted; after
 * it succeeds the card cannot be mounted again until a restart. */
esp_err_t bsp_sdcard_lend(sdmmc_card_t **card);
esp_err_t bsp_sdcard_unmount(void);
/* Deletes everything on the card, creates one partition and mounts it. Takes seconds. Fails while
 * an APP uses the card; meanwhile the card counts as in use and acquire fails at once. */
esp_err_t bsp_sdcard_format(void);
esp_err_t bsp_sdcard_get_info(bsp_sdcard_info_t *info);

/* The pins that wake the chip from light sleep: touch and BOOT, both low. While armed they belong to
 * the BSP. The callback runs in an interrupt, once per pin until the next rearm. */
typedef void (*bsp_wake_cb_t)(bool touch);
void bsp_wake_arm(bsp_wake_cb_t callback);
void bsp_wake_rearm(void);
void bsp_wake_disarm(void);

/* Switches off: panel, card and motion sensor, then deep sleep until BOOT is pressed again. Waits
 * for BOOT to be released. The caller stops its media and radios first. With the display lock. */
void bsp_power_off(void);
/* Deep sleep at once, without any cleaning up. Any task. */
void bsp_deep_sleep(void);

/* Driver/netif initialization only. Credentials and scanning belong to APPs. */
esp_err_t bsp_wifi_init(void);
/* Start the initialized radio. Does not connect. */
esp_err_t bsp_wifi_start(void);

#ifdef __cplusplus
}
#endif
