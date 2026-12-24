// Modified from the Waveshare factory application; see NOTICE.
#pragma once
#include <stdint.h>
#include "bsp/esp-bsp.h"
#include "ui_text.h"

struct settings_snapshot_t {
    int brightness, volume;
    esp_err_t controls_error, save_error;
    bool controls_pending;
    bool restart_pending;
    bool sd_busy, sd_checked, sd_formatting, sd_format_failed;
    esp_err_t sd_error;
    bsp_sdcard_info_t sd;
    char firmware[33], sdk[24], mac[18];
    uint32_t flash_mb, psram_mb;
};

// Call once after BSP startup and before opening APPs. Worker never accesses LVGL.
bool settings_service_start();
void settings_service_snapshot(settings_snapshot_t *out);
void settings_service_set_brightness(int percent, bool commit);
void settings_service_set_volume(int percent, bool commit);
bool settings_service_check_sd();
// Deletes everything on the card; the result is in sd, sd_error and sd_format_failed once sd_busy is false.
bool settings_service_format_sd();
// Save the choice and restart the board. A failed save sets save_error instead.
void settings_service_set_language(ui_lang_t lang);
void settings_service_set_region(uint8_t id);
void settings_service_set_dark_theme(bool dark);
