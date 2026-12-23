#pragma once
#include "lvgl.h"
#include "wifi_keymap.h"

namespace esp_brookesia::apps {
// Full-screen Wi-Fi text entry. Every method needs the LVGL lock.
class WifiKeyboard {
public:
    enum class Purpose {
        PASSWORD,          // submit needs a valid WPA password
        OPTIONAL_PASSWORD, // hidden network: empty means an open network
        NAME,              // network name, 1-32 characters, always shown as plain text
    };
    using Submit = void (*)(void *context, const char *text); // text is valid only during the call
    using Cancel = void (*)(void *context);
    ~WifiKeyboard();
    // Creates a full-screen overlay (360x360) as a child of parent. title: SSID or "Network name". submit_text: caption of the confirm key.
    bool open(lv_obj_t *parent, Purpose purpose, const char *title, const char *submit_text,
              Submit submit, Cancel cancel, void *context);
    void hide();                 // keeps the typed text, for a retry after a wrong password
    void show();                 // shows it again with the text kept
    void close();                // wipes the text and deletes the overlay; safe to call twice and when not open
    bool is_open() const;        // open or hidden
private:
    static constexpr int MAP_ENTRIES = WIFI_KEYMAP_BUTTONS + WIFI_KEYMAP_ROWS; // keys, row breaks, terminator
    static constexpr int BULLET_BYTES = 3;
    static void on_key(lv_event_t *event);
    static void on_touch(lv_event_t *event);
    static void on_key_draw(lv_event_t *event);
    static void on_eye(lv_event_t *event);
    static void on_delete(lv_event_t *event);
    static void deliver_submit(lv_timer_t *timer);
    static void deliver_cancel(lv_timer_t *timer);
    static void on_idle(lv_timer_t *timer);
    static void on_reveal(lv_timer_t *timer);
    void create_header(const char *title);
    void create_matrix();
    void create_preview();
    void press(uint32_t index);
    bool text_valid() const;
    void refresh();
    void refresh_keys();
    void refresh_field();
    void show_preview(uint32_t index);
    void hide_preview();
    void arm_idle();
    void stop_reveal();
    void schedule(lv_timer_cb_t deliver);
    void drop_pending();
    void wipe_text();
    void release();

    lv_obj_t *overlay_ = nullptr, *matrix_ = nullptr, *view_ = nullptr, *field_ = nullptr;
    lv_obj_t *cursor_ = nullptr, *eye_icon_ = nullptr, *preview_ = nullptr, *preview_label_ = nullptr;
    lv_timer_t *pending_ = nullptr, *idle_ = nullptr, *reveal_ = nullptr;
    Purpose purpose_ = Purpose::PASSWORD;
    Submit submit_ = nullptr;
    Cancel cancel_ = nullptr;
    void *context_ = nullptr;
    wifi_keymap_state_t keys_ = {};
    wifi_password_t text_ = {};
    // The labels point at these (static text), so that LVGL keeps no heap copy.
    char shown_[WIFI_PASSWORD_MAX * BULLET_BYTES + 1] = {};
    char preview_text_[2] = {};
    char submit_text_[24] = {};
    const char *map_[MAP_ENTRIES] = {};
    bool plain_ = false, revealing_ = false;
};
}
