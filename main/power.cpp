#include "power.hpp"
#include "settings_service.h"
#include "tailscale_service.h"
#include "bsp/esp-bsp.h"
#include "esp_log.h"
#include "esp_pm.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "sdkconfig.h"

namespace {
constexpr const char *TAG = "power";
esp_pm_lock_handle_t no_sleep;
bool sleep_allowed;
constexpr uint64_t OFF_DEADLINE_US = 30 * 1000 * 1000;

void off_overdue(void *) { bsp_deep_sleep(); }

// Closing an app joins its workers, which closes their files, codecs and Bluetooth.
void close_apps(esp_brookesia::systems::phone::Phone *phone)
{
    using esp_brookesia::systems::base::Context;
    auto &manager = phone->getManager();
    // Bounded: closing an app of a group starts the group's menu, which closes next.
    for (int i = 0; i < 16 && manager.getRunningAppCount(); ++i) {
        const Context::AppEventData data = {.id = manager.getRunningAppByIdenx(0)->getId(),
                                            .type = Context::AppEventType::STOP, .data = nullptr};
        phone->sendAppEvent(&data);
    }
}

void finish_saving_settings()
{
    settings_snapshot_t settings;
    for (int i = 0; i < 100; ++i) {
        settings_service_snapshot(&settings);
        if (!settings.controls_pending) return;
        vTaskDelay(pdMS_TO_TICKS(10));
    }
}
}

esp_err_t power_start()
{
    // The lock is taken first, so there is no moment in which the chip may already sleep.
    esp_err_t ret = esp_pm_lock_create(ESP_PM_NO_LIGHT_SLEEP, 0, "app", &no_sleep);
    if (ret == ESP_OK) ret = esp_pm_lock_acquire(no_sleep);
    if (ret == ESP_OK) {
        esp_pm_config_t config = {};
        config.max_freq_mhz = CONFIG_ESP_DEFAULT_CPU_FREQ_MHZ;
        config.min_freq_mhz = CONFIG_XTAL_FREQ;
        config.light_sleep_enable = true;
        ret = esp_pm_configure(&config);
    }
    if (ret != ESP_OK) ESP_LOGW(TAG, "The clock stays fixed: %s", esp_err_to_name(ret));
    return ret;
}

void power_allow_light_sleep(bool allow)
{
    if (!no_sleep || allow == sleep_allowed) return;
    const esp_err_t ret = allow ? esp_pm_lock_release(no_sleep) : esp_pm_lock_acquire(no_sleep);
    if (ret == ESP_OK) sleep_allowed = allow;
    else ESP_LOGW(TAG, "Light sleep lock: %s", esp_err_to_name(ret));
}

void power_off(esp_brookesia::systems::phone::Phone *phone)
{
    ESP_LOGI(TAG, "Switching off");
    bsp_display_brightness_limit(0); // at once, as the answer to the held button
    // Whatever gets stuck below, the board still goes off.
    esp_timer_create_args_t args = {};
    args.callback = off_overdue;
    args.name = "off";
    esp_timer_handle_t deadline;
    if (esp_timer_create(&args, &deadline) == ESP_OK) esp_timer_start_once(deadline, OFF_DEADLINE_US);
    close_apps(phone);
    finish_saving_settings();
    tailscale_service_stop_for_shutdown(5000);
    if (bsp_get_init_status()->wifi == ESP_OK) esp_wifi_stop();
    bsp_power_off();
}
