// Modified from the Waveshare factory application; see NOTICE.
#include <new>
#include "bsp/esp-bsp.h"
#include "esp_log.h"
#include "esp_brookesia.hpp"
#include "dark/stylesheet.hpp"
#include "Settings.hpp"
#include "DrawingBoard.hpp"
#include "Photos.hpp"
#include "LuckyWheel.hpp"
#include "Watch.hpp"
#include "Weather.hpp"
#include "Music.hpp"
#include "Sensor.hpp"
#include "Battery.hpp"
#include "battery_service.hpp"
#include "esp_timer.h"
#include "Games.hpp"
#include "MicTest.hpp"
#include "ButtonTest.hpp"
#include "Assistant.hpp"
#include "DisplayTest.hpp"
#include "AppGroup.hpp"
#include "VideoPlayer.hpp"
#include "Remote.hpp"
#include "chipmunk2d_game.hpp"
#include "wifi_manager.h"
#include "tailscale_service.h"
#include "settings_service.h"
#include "ui_fonts.h"
#include "ui_text.h"
#include "usb_disk.h"
#include "wallpaper.hpp"
#include "standby.hpp"
#include "power.hpp"

using namespace esp_brookesia;
using namespace esp_brookesia::gui;
using namespace esp_brookesia::systems::phone;
using namespace esp_brookesia::apps;
static const char *TAG = "main";
LV_IMAGE_DECLARE(img_app_diagnostics);
LV_IMAGE_DECLARE(img_app_games);
LV_IMAGE_DECLARE(img_app_multimedia);

static void refresh_desktop(Phone *phone)
{
    auto *status = phone->getDisplay().getStatusBar();
    struct tm now = {};
    if (status) {
        if (wifi_manager_get_local_time(&now)) status->setClock(now.tm_hour, now.tm_min);
        status->setWifiIconState(wifi_manager_is_connected() ? 2 : 0);
        const auto sample = battery_service_snapshot();
        const auto state = battery_state(sample, esp_timer_get_time());
        if (battery_has_values(state)) {
            status->setBatteryPercent(state == BatteryState::Charging, sample.data.percent);
            status->showBatteryPercent();
        } else {
            status->hideBatteryIcon();
            status->hideBatteryPercent();
        }
    }
}

static void update_desktop(lv_timer_t *timer)
{
    refresh_desktop(static_cast<Phone *>(lv_timer_get_user_data(timer)));
}

static bool app_start()
{
    LvLock::registerCallbacks([](int timeout_ms) {
        return bsp_display_lock(timeout_ms);
    }, []() { bsp_display_unlock(); return true; });
    LvLockGuard guard;
    auto *phone = new (std::nothrow) Phone(bsp_display_get());
    if (!phone) return false;
    auto *touch = bsp_display_get_input_dev();
    if (touch && !phone->setTouchDevice(touch)) return false;
    if (!phone->addStylesheet(STYLESHEET_360_360_DARK) ||
        !phone->activateStylesheet(STYLESHEET_360_360_DARK) || !phone->begin()) return false;
    if (!wallpaper_start(phone->getDisplay().getMainScreenObject())) ESP_LOGW(TAG, "Wallpaper unavailable");
    // Hide the framework's default 100% until the first valid gauge sample.
    refresh_desktop(phone);

    // The apps of a group are installed after it and have no desktop icon.
    struct Entry { const char *name; systems::phone::App *app; AppGroup *group = nullptr; };
    auto *diagnostics = new (std::nothrow) AppGroup(tr(TXT_APP_DIAGNOSTICS), &img_app_diagnostics);
    auto *multimedia = new (std::nothrow) AppGroup(tr(TXT_APP_MULTIMEDIA), &img_app_multimedia);
    auto *games = new (std::nothrow) AppGroup(tr(TXT_APP_GAMES), &img_app_games);
    const Entry apps[] = {
        {"Settings", Settings::requestInstance()},
        {"Diagnostics", diagnostics},
        {"Display Test", DisplayTest::requestInstance(), diagnostics},
        {"Battery", Battery::requestInstance(), diagnostics},
        {"Touch Test", DrawingBoard::requestInstance(), diagnostics},
        {"Sensor", Sensor::requestInstance(), diagnostics},
        {"Mic Test", MicTest::requestInstance(), diagnostics},
        {"Button Test", ButtonTest::requestInstance(), diagnostics},
        {"Multimedia", multimedia},
        {"Photos", Photos::requestInstance(), multimedia},
        {"Music", Music::requestInstance(), multimedia},
        {"Video", VideoPlayer::requestInstance(), multimedia},
        {"Remote", Remote::requestInstance(), multimedia},
        {"Weather", Weather::requestInstance()},
        {"Games", games},
        {"2048", Games::requestInstance(), games},
        {"Gravity", bsp_get_init_status()->imu == ESP_OK ? PhoneChipmunk2d::requestInstance() : nullptr, games},
        {"Lucky Wheel", LuckyWheel::requestInstance(), games},
        {"Watch", Watch::requestInstance()},
    };
    unsigned installed = 0;
    for (const auto &entry : apps) {
        const int id = entry.app ? phone->installApp(entry.app) : -1;
        if (id < 0) {
            ESP_LOGW(TAG, "%s unavailable", entry.name);
            continue;
        }
        ++installed;
        ESP_LOGI(TAG, "%s installed, ID=%d", entry.name, id);
        // Without its group an app keeps the desktop icon.
        if (!entry.group || entry.group->getId() < systems::phone::App::APP_ID_MIN) continue;
        if (!phone->getDisplay().getAppLauncher()->removeIcon(id)) ESP_LOGW(TAG, "%s keeps its desktop icon", entry.name);
        entry.group->add(entry.app);
    }
    // Opened by BOOT only. The framework gives every installed app an icon, so it is removed.
    auto *assistant = Assistant::requestInstance();
    const int assistant_id = assistant ? phone->installApp(assistant) : -1;
    if (assistant_id < 0) ESP_LOGW(TAG, "Assistant unavailable");
    else if (!phone->getDisplay().getAppLauncher()->removeIcon(assistant_id)) ESP_LOGW(TAG, "Assistant keeps its desktop icon");
    if (!lv_timer_create(update_desktop, 1000, phone)) ESP_LOGW(TAG, "Desktop timer unavailable");
    if (!usb_disk_prompt_start()) ESP_LOGW(TAG, "USB disk prompt unavailable");
    if (!standby_start(phone)) ESP_LOGW(TAG, "No standby: the screen stays on");
    ESP_LOGI(TAG, "1.85B round desktop ready: 360x360, 2x2 icons/page, %u/%u APPs", installed,
             unsigned(sizeof(apps) / sizeof(apps[0])));
    return installed > 0;
}

static void desktop_start()
{
    // Not in disk mode: the USB OTG driver holds no lock against a slower bus clock.
    power_start();
    if (!battery_service_start()) ESP_LOGE(TAG, "Battery worker unavailable");
    if (!wifi_manager_init()) ESP_LOGE(TAG, "Network worker unavailable");
    if (!tailscale_service_init()) ESP_LOGE(TAG, "Tailscale unavailable");
    if (!app_start()) {
        ESP_LOGE(TAG, "Desktop startup failed");
        if (bsp_display_lock(1000)) {
            auto *label = lv_label_create(lv_screen_active());
            lv_obj_set_style_text_font(label, &ui_font_18, 0);
            lv_label_set_text(label, tr(TXT_BOOT_FAILED));
            lv_obj_center(label);
            bsp_display_unlock();
        }
    }
}

extern "C" void app_main(void)
{
    const bool disk = usb_disk_requested();
    const esp_err_t ret = bsp_init(disk);
    if (ret != ESP_OK) { ESP_LOGE(TAG, "BSP startup failed: %s", esp_err_to_name(ret)); return; }
    if (!settings_service_start()) ESP_LOGE(TAG, "Settings worker unavailable");
    if (disk) usb_disk_run();
    else desktop_start();
    const esp_err_t shown = bsp_display_show();
    if (shown != ESP_OK) ESP_LOGE(TAG, "Initial display failed: %s", esp_err_to_name(shown));
    ESP_LOGI(TAG, "Startup main-task stack: %u bytes minimum free (configured %u)",
             static_cast<unsigned>(uxTaskGetStackHighWaterMark(nullptr)),
             static_cast<unsigned>(CONFIG_ESP_MAIN_TASK_STACK_SIZE));
}
