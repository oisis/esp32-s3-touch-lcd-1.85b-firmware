#include "screen_idle.hpp"
#include "screen_idle_rules.h"
#include "DisplayTest.hpp"
#include "chipmunk2d_game.hpp"
#include "bsp/esp-bsp.h"
#include "esp_log.h"
#include "usb_disk.h"
#include "video_init/video_init.h"

using namespace esp_brookesia::apps;
using esp_brookesia::systems::phone::Phone;

// Everything here runs on the LVGL task.
namespace {
constexpr const char *TAG = "screen_idle";
constexpr uint32_t PERIOD_MS = 100;

screen_idle_t idle;
screen_idle_state_t shown; // what the backlight and the button are set to
lv_indev_t *touch;
lv_indev_read_cb_t read_touch;
uint32_t button_presses;
bool usb_offered;

uint32_t presses() { return bsp_user_button_get_press_count() + bsp_user_button_get_wake_count(); }

void apply()
{
    if (shown == idle.state) return;
    if (bsp_display_brightness_limit(screen_idle_limit(idle.state)) != ESP_OK) return; // the next tick tries again
    // A finger resting since before the dimming must not end as a click on a control.
    if (shown == SCREEN_IDLE_ACTIVE && idle.touching) lv_indev_wait_release(touch);
    shown = idle.state;
    bsp_user_button_wake_only(shown != SCREEN_IDLE_ACTIVE);
    ESP_LOGI(TAG, "%s", shown == SCREEN_IDLE_ACTIVE ? "On" : shown == SCREEN_IDLE_DIM ? "Dimmed" : "Off");
}

void read(lv_indev_t *input, lv_indev_data_t *data)
{
    read_touch(input, data);
    const bool pressed = data->state == LV_INDEV_STATE_PRESSED;
    if (screen_idle_touch(&idle, lv_tick_get(), pressed, data->point.x, data->point.y))
        data->state = LV_INDEV_STATE_RELEASED;
    apply();
}

// These are watched without touching the board, or are used by tilting it.
bool held(Phone *phone)
{
    if (video_player_is_playing()) return true;
    // An app paused behind the recent-apps view still counts as the active one.
    const auto *recents = phone->getDisplay().getRecentsScreen();
    if (recents && recents->checkVisible()) return false;
    const auto *active = phone->getManager().getActiveApp();
    if (!active) return false;
    if (active == DisplayTest::requestInstance()) return true;
    return bsp_get_init_status()->imu == ESP_OK && active == PhoneChipmunk2d::requestInstance();
}

void tick(lv_timer_t *timer)
{
    const uint32_t now = lv_tick_get();
    const uint32_t count = presses();
    const bool offered = usb_disk_prompt_shown();
    if (count != button_presses || (offered && !usb_offered)) screen_idle_used(&idle, now);
    button_presses = count;
    usb_offered = offered;
    screen_idle_update(&idle, now, held(static_cast<Phone *>(lv_timer_get_user_data(timer))));
    apply();
}
}

bool screen_idle_start(Phone *phone)
{
    touch = bsp_display_get_input_dev();
    // Without touch only BOOT could wake the screen, so it stays on.
    if (!touch || !lv_timer_create(tick, PERIOD_MS, phone)) return false;
    button_presses = presses();
    screen_idle_init(&idle, lv_tick_get());
    read_touch = lv_indev_get_read_cb(touch);
    lv_indev_set_read_cb(touch, read);
    return true;
}
