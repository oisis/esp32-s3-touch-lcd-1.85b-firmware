#include "standby.hpp"
#include <atomic>
#include "standby_rules.h"
#include "power.hpp"
#include "app_support.hpp"
#include "battery_service.hpp"
#include "DisplayTest.hpp"
#include "Assistant.hpp"
#include "Settings.hpp"
#include "chipmunk2d_game.hpp"
#include "bsp/esp-bsp.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/timers.h"
#include "usb_disk.h"
#include "tailscale_service.h"
#include "video_init/video_init.h"

using namespace esp_brookesia::apps;
using esp_brookesia::systems::phone::Phone;

// Everything runs on the LVGL task, except the three callbacks that say so.
namespace {
constexpr const char *TAG = "standby";
constexpr uint32_t PERIOD_MS = 33;
constexpr uint32_t NAP_US = 250 * 1000;
constexpr uint32_t AWAKE_MS = 500; // after BOOT wakes the chip: enough to debounce its press
constexpr int BATTERY_DRAIN_MA = -3;

struct ButtonEdge { uint32_t ms; bool pressed; };

Phone *phone;
standby_t rules;
standby_state_t shown; // what the screen and the sensors are set to
lv_indev_t *touch;
lv_indev_read_cb_t read_touch;
QueueHandle_t edges;
esp_timer_handle_t nap_timer;
std::atomic<bool> touch_woke, boot_woke;
bool awake;
uint32_t awake_since;
bool usb_offered;
bool in_standby; // from the first dark screen until the last view is back
PhoneChipmunk2d *paused_game;
lv_obj_t *eyes_cover, *eyes_canvas;
uint16_t *eyes_pixels;
int eyes_drawn = -1;

uint32_t now_ms() { return lv_tick_get(); }

bool boot_pressed()
{
    bool pressed = false;
    return bsp_button_get_pressed(BSP_BUTTON_ID_BOOT, &pressed) == ESP_OK && pressed;
}

// The double press of BOOT opens the dictation screen.
void assistant_requested()
{
    if (auto *assistant = Assistant::requestInstance()) assistant->open();
}

bool create_eyes()
{
    eyes_pixels = static_cast<uint16_t *>(heap_caps_malloc(EYES_W * EYES_H * sizeof(uint16_t), MALLOC_CAP_SPIRAM));
    if (!eyes_pixels) return false;
    // Above the status bar, the wallpaper and the keyboard.
    eyes_cover = lv_obj_create(lv_layer_sys());
    lv_obj_remove_style_all(eyes_cover);
    lv_obj_set_size(eyes_cover, BSP_LCD_H_RES, BSP_LCD_V_RES);
    lv_obj_set_style_bg_color(eyes_cover, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(eyes_cover, LV_OPA_COVER, 0);
    lv_obj_remove_flag(eyes_cover, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(eyes_cover, LV_OBJ_FLAG_HIDDEN);
    eyes_canvas = lv_canvas_create(eyes_cover);
    lv_canvas_set_buffer(eyes_canvas, eyes_pixels, EYES_W, EYES_H, LV_COLOR_FORMAT_RGB565);
    lv_obj_center(eyes_canvas);
    return true;
}

void draw_eyes(int openness)
{
    if (openness == eyes_drawn) return;
    eyes_drawn = openness;
    eyes_draw(eyes_pixels, openness);
    lv_image_cache_drop(lv_canvas_get_draw_buf(eyes_canvas));
    lv_obj_invalidate(eyes_canvas);
}

void animate_eyes(uint32_t now)
{
    if (!eyes_cover) return;
    draw_eyes(eyes_openness(shown == STANDBY_CLOSING ? EYES_CLOSING : EYES_LOOKING, now - rules.phase_ms));
}

void show_eyes(bool show)
{
    if (!eyes_cover) return;
    if (show) lv_obj_remove_flag(eyes_cover, LV_OBJ_FLAG_HIDDEN);
    else lv_obj_add_flag(eyes_cover, LV_OBJ_FLAG_HIDDEN);
}

// An app paused behind the recent-apps view still counts as the active one.
const void *app_in_front()
{
    const auto *recents = phone->getDisplay().getRecentsScreen();
    if (recents && recents->checkVisible()) return nullptr;
    return phone->getManager().getActiveApp();
}

bool gravity_in_front()
{
    return bsp_get_init_status()->imu == ESP_OK &&
           app_in_front() == static_cast<esp_brookesia::systems::base::App *>(PhoneChipmunk2d::requestInstance());
}

// These are watched without touching the board, or are used by tilting it.
bool held()
{
    if (video_player_is_playing()) return true;
    const auto *assistant = Assistant::requestInstance();
    if (assistant && assistant->listening()) return true;
    if (app_in_front() == static_cast<esp_brookesia::systems::base::App *>(DisplayTest::requestInstance())) return true;
    const auto *settings = Settings::requestInstance();
    if (settings && app_in_front() == static_cast<const esp_brookesia::systems::base::App *>(settings) && settings->loginCodeShown()) return true;
    return gravity_in_front();
}

void begin_standby()
{
    if (in_standby) return;
    in_standby = true;
    ESP_LOGI(TAG, "Standby");
    tailscale_service_set_standby(true);
    video_player_stop();
    if (auto *assistant = Assistant::requestInstance()) assistant->stopPlayback();
    if (gravity_in_front()) {
        paused_game = PhoneChipmunk2d::requestInstance();
        paused_game->standbyPause();
    }
    AppWorker::setUnseen(true);
    // Without eyes there is nothing to show for a movement.
    if (rules.eyes && bsp_get_init_status()->imu == ESP_OK && bsp_imu_wake_on_motion(true) != ESP_OK)
        ESP_LOGW(TAG, "Wake on motion unavailable");
}

void end_standby()
{
    if (!in_standby) return;
    in_standby = false;
    ESP_LOGI(TAG, "In use again");
    tailscale_service_set_standby(false);
    if (bsp_get_init_status()->imu == ESP_OK && bsp_imu_wake_on_motion(false) != ESP_OK)
        ESP_LOGW(TAG, "The motion sensor stays in wake on motion");
    if (paused_game) paused_game->standbyResume();
    paused_game = nullptr;
    AppWorker::setUnseen(false);
}

// Timer service task.
void resume_after_wake(void *, uint32_t boot)
{
    // Restarted here, so that even a short press is still down when it is sampled.
    if (boot) bsp_user_button_sleep(false);
    esp_lv_adapter_resume();
}

// Interrupt.
void woken(bool by_touch)
{
    (by_touch ? touch_woke : boot_woke) = true;
    BaseType_t higher_priority_woken = pdFALSE;
    xTimerPendFunctionCallFromISR(resume_after_wake, nullptr, !by_touch, &higher_priority_woken);
    portYIELD_FROM_ISR(higher_priority_woken);
}

void enter_dark()
{
    begin_standby();
    show_eyes(false);
    if (bsp_display_sleep(true) != ESP_OK) ESP_LOGW(TAG, "The panel does not sleep");
    bsp_wake_arm(woken);
}

void leave_dark()
{
    power_allow_light_sleep(false);
    esp_timer_stop(nap_timer);
    bsp_wake_disarm();
    bsp_user_button_sleep(false);
    awake = false;
}

void apply()
{
    const standby_state_t from = shown;
    if (from == rules.state) return;
    shown = rules.state;
    // A finger resting since before the eyes must not end as a click on a control.
    if (from == STANDBY_ACTIVE && rules.touching && touch) lv_indev_wait_release(touch);
    if (shown == STANDBY_DARK) {
        enter_dark();
        return;
    }
    if (from == STANDBY_DARK) leave_dark();
    if (shown == STANDBY_ACTIVE) {
        show_eyes(false);
        end_standby();
    } else {
        // The video draws past LVGL, so it stops before the eyes come.
        if (shown == STANDBY_CLOSING) video_player_stop();
        eyes_drawn = -1;
        animate_eyes(rules.phase_ms);
        show_eyes(true);
    }
    // The panel wakes with what was set up above already in its first frame.
    if (from == STANDBY_DARK) {
        if (bsp_display_sleep(false) != ESP_OK) ESP_LOGW(TAG, "The panel does not wake");
        standby_shown(&rules, now_ms());
    }
}

// The LVGL task stops when this timer run is over; a wake-up or the timer starts it again.
void nap()
{
    if (esp_lv_adapter_pause(0) != ESP_OK) return;
    // The button timer stops before the interrupts run, so that a wake-up cannot be undone here.
    bsp_user_button_sleep(true);
    // Woken during this timer run: its resume came before the pause.
    if (touch_woke || boot_woke) {
        esp_lv_adapter_resume();
        return;
    }
    bsp_wake_rearm();
    esp_timer_stop(nap_timer);
    if (esp_timer_start_once(nap_timer, NAP_US) != ESP_OK) esp_lv_adapter_resume();
}

// Light sleep only on battery: on USB power it saves nothing worth having.
bool on_battery()
{
    const BatterySnapshot sample = battery_service_snapshot();
    return battery_has_values(battery_state(sample, esp_timer_get_time())) &&
           sample.data.current_ma <= BATTERY_DRAIN_MA;
}

void act(standby_action_t action)
{
    if (action == STANDBY_APP_PRESS) BootPress::deliver();
    else if (action == STANDBY_ASSISTANT) assistant_requested();
    else if (action == STANDBY_POWER_OFF && boot_pressed()) power_off(phone);
}

void tick(lv_timer_t *)
{
    const bool woke_by_boot = boot_woke.exchange(false);
    ButtonEdge edge;
    while (xQueueReceive(edges, &edge, 0) == pdTRUE) {
        const standby_action_t pressed = standby_button(&rules, edge.ms, edge.pressed, BootPress::claimed());
        if (pressed == STANDBY_NOTHING) continue;
        apply(); // the board is awake before anything opens
        act(pressed);
    }
    // Read after the edges, so that none of them lies in the future.
    const uint32_t now = now_ms();
    if (woke_by_boot) {
        bsp_user_button_sleep(false);
        awake = true;
        awake_since = now;
    }
    if (touch_woke.exchange(false)) standby_touch_wake(&rules, now);
    // A press from before the start may end before the button driver ever saw it.
    if (rules.stale && !boot_pressed()) standby_button(&rules, now, false, false);
    const bool offered = usb_disk_prompt_shown();
    if (offered && !usb_offered) standby_used(&rules, now);
    usb_offered = offered;
    if (in_standby && bsp_imu_motion()) standby_motion(&rules, now);
    // Without touch nothing but BOOT could tell that the board is in use.
    const standby_action_t action = standby_update(&rules, now, !touch || held(), BootPress::claimed());
    apply();
    act(action);
    if (shown == STANDBY_CLOSING || shown == STANDBY_LOOKING) animate_eyes(now_ms());
    if (shown != STANDBY_DARK) return;
    power_allow_light_sleep(on_battery());
    if (awake && now - awake_since < AWAKE_MS) return;
    awake = false;
    nap();
}

void read(lv_indev_t *input, lv_indev_data_t *data)
{
    read_touch(input, data);
    const bool pressed = data->state == LV_INDEV_STATE_PRESSED;
    if (standby_touch(&rules, now_ms(), pressed, data->point.x, data->point.y))
        data->state = LV_INDEV_STATE_RELEASED;
}

// esp_timer task.
void button_edge(bool pressed)
{
    const ButtonEdge edge = {static_cast<uint32_t>(esp_timer_get_time() / 1000), pressed};
    xQueueSend(edges, &edge, 0);
}

// esp_timer task.
void nap_over(void *) { esp_lv_adapter_resume(); }
}

bool standby_start(Phone *system)
{
    phone = system;
    edges = xQueueCreate(16, sizeof(ButtonEdge));
    esp_timer_create_args_t args = {};
    args.callback = nap_over;
    args.name = "nap";
    if (!edges || esp_timer_create(&args, &nap_timer) != ESP_OK) return false;
    const bool eyes = create_eyes();
    if (!eyes) ESP_LOGW(TAG, "No memory for the eyes");
    standby_init(&rules, now_ms(), eyes, boot_pressed());
    if (!lv_timer_create(tick, PERIOD_MS, nullptr)) return false;
    bsp_user_button_set_callback(button_edge);
    touch = bsp_display_get_input_dev();
    if (touch) {
        read_touch = lv_indev_get_read_cb(touch);
        lv_indev_set_read_cb(touch, read);
    }
    return true;
}
