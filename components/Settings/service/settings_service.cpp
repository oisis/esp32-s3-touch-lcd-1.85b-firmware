// Modified from the Waveshare factory application; see NOTICE.
#include "bsp_board_extra.h"
#include "settings_service.h"
#include "esp_log.h"
#include "ui_theme.h"
#include <algorithm>
#include <cstdio>
#include <cstring>
#include "esp_app_desc.h"
#include "esp_flash.h"
#include "esp_heap_caps.h"
#include "esp_mac.h"
#include "esp_psram.h"
#include "esp_system.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "nvs.h"
#include "regions.h"

namespace {
portMUX_TYPE mutex = portMUX_INITIALIZER_UNLOCKED;
TaskHandle_t worker_handle;
settings_snapshot_t state = {};
bool sd_requested, format_requested, brightness_requested, volume_requested, save_requested;
const char *restart_key; // setting to save before a restart, or nullptr
uint8_t restart_value;
uint32_t controls_revision;

esp_err_t save_controls(int brightness, int volume)
{
    nvs_handle_t nvs;
    esp_err_t ret = nvs_open("ui_settings", NVS_READWRITE, &nvs);
    if (ret != ESP_OK) return ret;
    ret = nvs_set_u8(nvs, "brightness", brightness);
    if (ret == ESP_OK) ret = nvs_set_u8(nvs, "volume", volume);
    if (ret == ESP_OK) ret = nvs_commit(nvs);
    nvs_close(nvs);
    return ret;
}

constexpr char TAG[] = "settings";

esp_err_t save_value(const char *key, uint8_t value)
{
    nvs_handle_t nvs;
    esp_err_t ret = nvs_open("ui_settings", NVS_READWRITE, &nvs);
    if (ret != ESP_OK) return ret;
    ret = nvs_set_u8(nvs, key, value);
    if (ret == ESP_OK) ret = nvs_commit(nvs);
    nvs_close(nvs);
    return ret;
}

// The language, the time zone and the theme are only read at boot, so a new choice needs a restart.
void save_and_restart(const char *key, uint8_t value)
{
    const esp_err_t ret = save_value(key, value);
    if (ret == ESP_OK) {
        ESP_LOGI(TAG, "New %s saved, restarting", key);
        esp_restart();
    }
    portENTER_CRITICAL(&mutex);
    state.save_error = ret;
    state.restart_pending = false;
    portEXIT_CRITICAL(&mutex);
}

void check_sd(bool format)
{
    const esp_err_t formatted = format ? bsp_sdcard_format() : ESP_OK;
    bsp_sdcard_info_t info = {};
    esp_err_t ret = bsp_sdcard_acquire();
    if (ret == ESP_OK) {
        ret = bsp_sdcard_get_info(&info);
        bsp_sdcard_release();
    }
    if (formatted != ESP_OK) ret = formatted;
    portENTER_CRITICAL(&mutex);
    state.sd = info;
    state.sd_error = ret;
    state.sd_busy = state.sd_formatting = false;
    state.sd_format_failed = formatted != ESP_OK;
    state.sd_checked = true;
    portEXIT_CRITICAL(&mutex);
}

void worker(void *)
{
    for (;;) {
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        portENTER_CRITICAL(&mutex);
        bool do_sd = sd_requested, do_format = format_requested;
        bool do_brightness = brightness_requested, do_volume = volume_requested, do_save = save_requested;
        const char *const key = restart_key;
        const uint8_t value = restart_value;
        int brightness = state.brightness, volume = state.volume;
        uint32_t revision = controls_revision;
        sd_requested = format_requested = brightness_requested = volume_requested = save_requested = false;
        restart_key = nullptr;
        portEXIT_CRITICAL(&mutex);
        esp_err_t ret = ESP_OK;
        if (do_brightness) ret = bsp_display_brightness_set(brightness);
        if (do_volume) {
            esp_err_t audio_ret = bsp_extra_codec_volume_set(volume, nullptr);
            if (ret == ESP_OK) ret = audio_ret;
        }
        esp_err_t saved = do_save && ret == ESP_OK
            ? save_controls(bsp_display_brightness_get(), bsp_extra_codec_volume_get()) : ret;
        portENTER_CRITICAL(&mutex);
        if (revision == controls_revision) {
            if (do_brightness || do_volume) { state.controls_pending = false; state.controls_error = ret; }
            if (do_save) state.save_error = saved;
        }
        portEXIT_CRITICAL(&mutex);
        if (do_sd) check_sd(do_format);
        // Last: pending brightness and volume are saved before the restart.
        if (key) save_and_restart(key, value);
    }
}

void request_restart(const char *key, uint8_t value)
{
    if (!worker_handle) return;
    portENTER_CRITICAL(&mutex);
    restart_key = key;
    restart_value = value;
    state.restart_pending = true;
    state.save_error = ESP_OK;
    portEXIT_CRITICAL(&mutex);
    xTaskNotifyGive(worker_handle);
}
}

bool settings_service_start()
{
    if (worker_handle) return true;
    state.brightness = bsp_display_brightness_get();
    state.volume = bsp_extra_codec_volume_get();
    nvs_handle_t nvs;
    if (nvs_open("ui_settings", NVS_READONLY, &nvs) == ESP_OK) {
        uint8_t value;
        if (nvs_get_u8(nvs, "brightness", &value) == ESP_OK && value >= 10 && value <= 100) {
            if (bsp_display_brightness_set(value) == ESP_OK) state.brightness = value;
        }
        if (nvs_get_u8(nvs, "volume", &value) == ESP_OK && value <= 100) {
            if (bsp_extra_codec_volume_set(value, nullptr) == ESP_OK) state.volume = value;
        }
        if (nvs_get_u8(nvs, "language", &value) == ESP_OK && value < UI_LANG_COUNT) {
            ui_lang_set(static_cast<ui_lang_t>(value));
        }
        if (nvs_get_u8(nvs, "dark", &value) == ESP_OK) ui_theme_set_dark(value == 1);
        if (nvs_get_u8(nvs, "region", &value) == ESP_OK) region_select(value);
        nvs_close(nvs);
    }
    uint8_t mac[6] = {};
    uint32_t flash = 0;
    esp_read_mac(mac, ESP_MAC_WIFI_STA);
    esp_flash_get_size(nullptr, &flash);
    std::snprintf(state.mac, sizeof(state.mac), "%02X:%02X:%02X:%02X:%02X:%02X", mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
    // scripts/build.sh adds the commit after a plus sign.
    const char *version = esp_app_get_description()->version;
    std::snprintf(state.firmware, sizeof(state.firmware), "%.*s", int(std::strcspn(version, "+")), version);
    std::snprintf(state.sdk, sizeof(state.sdk), "%s", esp_get_idf_version());
    state.flash_mb = flash / (1024 * 1024);
    state.psram_mb = esp_psram_get_size() / (1024 * 1024);
    return xTaskCreate(worker, "settings", 5120, nullptr, 2, &worker_handle) == pdPASS;
}

void settings_service_snapshot(settings_snapshot_t *out)
{
    if (!out) return;
    portENTER_CRITICAL(&mutex);
    *out = state;
    portEXIT_CRITICAL(&mutex);
    if (!out->controls_pending) {
        out->brightness = bsp_display_brightness_get();
        out->volume = bsp_extra_codec_volume_get();
    }
}

void settings_service_set_brightness(int percent, bool commit)
{
    if (!worker_handle) return;
    portENTER_CRITICAL(&mutex);
    state.brightness = std::clamp(percent, 10, 100);
    state.controls_pending = brightness_requested = true;
    save_requested |= commit;
    ++controls_revision;
    portEXIT_CRITICAL(&mutex);
    xTaskNotifyGive(worker_handle);
}

void settings_service_set_volume(int percent, bool commit)
{
    if (!worker_handle) return;
    portENTER_CRITICAL(&mutex);
    state.volume = std::clamp(percent, 0, 100);
    state.controls_pending = volume_requested = true;
    save_requested |= commit;
    ++controls_revision;
    portEXIT_CRITICAL(&mutex);
    xTaskNotifyGive(worker_handle);
}

static bool request_sd(bool format)
{
    if (!worker_handle) return false;
    portENTER_CRITICAL(&mutex);
    bool accepted = !state.sd_busy;
    if (accepted) {
        state.sd_busy = sd_requested = true;
        state.sd_formatting = format_requested = format;
        state.sd_format_failed = false;
    }
    portEXIT_CRITICAL(&mutex);
    if (accepted) xTaskNotifyGive(worker_handle);
    return accepted;
}

bool settings_service_check_sd() { return request_sd(false); }

bool settings_service_format_sd() { return request_sd(true); }

void settings_service_set_language(ui_lang_t lang) { request_restart("language", lang); }

void settings_service_set_region(uint8_t id) { request_restart("region", id); }

void settings_service_set_dark_theme(bool dark) { request_restart("dark", dark); }
