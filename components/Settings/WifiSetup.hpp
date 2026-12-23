// Wi-Fi setup pages inside Settings: network list, details, password entry and join result.
#pragma once
#include "WifiKeyboard.hpp"
#include "ui_text.h"
#include "wifi_manager.h"

namespace esp_brookesia::apps {
class WifiSetup {
public:
    /* Draws into body and title; the keyboard covers overlay. */
    void open(lv_obj_t *overlay, lv_obj_t *body, lv_obj_t *title);
    void refresh();
    /* One step up. False on the list: the caller leaves Wi-Fi setup. */
    bool back();
    /* The app goes to the background: drop the password and a running join. */
    void suspend();
    /* Call before the objects given to open() are deleted or reused. Safe twice. */
    void close();
private:
    enum View { LIST, KEYBOARD, DETAILS, FORGET_CONFIRM, OPEN_WARNING, JOINING, RESULT };
    static void event(lv_event_t *event);
    static void submit_name(void *context, const char *text);
    static void submit_password(void *context, const char *text);
    static void cancel_keyboard(void *context);
    void clear();
    void show_list();
    void build_list();
    void update_list_status();
    void add_current_row(lv_obj_t *list, ui_text_id_t state);
    void add_network_row(lv_obj_t *list, unsigned index);
    void show_step(View view, ui_text_id_t message);
    void add_step_button(ui_text_id_t text, int slot, int action, bool primary = false);
    void show_details();
    void show_open_warning();
    void show_joining();
    void show_result(ui_text_id_t message, ui_text_id_t retry_text = TXT_COUNT);
    void show_join_error(wifi_join_error_t error);
    void choose(unsigned index);
    void open_keyboard(WifiKeyboard::Purpose purpose);
    void join(const char *password);
    void retry();
    void forget();
    void leave_flow();
    void return_to_list();
    void start_scan();
    void follow_join(const wifi_manager_snapshot_t &wifi);

    lv_obj_t *overlay_ = nullptr, *body_ = nullptr, *title_ = nullptr;
    /* status_, retry_ and scan_again_ exist only while the list is in body_. */
    lv_obj_t *status_ = nullptr, *retry_ = nullptr, *scan_again_ = nullptr, *state_ = nullptr;
    WifiKeyboard keyboard_;
    WifiKeyboard::Purpose purpose_ = WifiKeyboard::Purpose::PASSWORD;
    View view_ = LIST;
    wifi_scan_snapshot_t scan_ = {}; /* what the list rows were built from */
    char current_[33] = {};          /* network on top of the list */
    char ssid_[33] = {};             /* network the user works with */
    wifi_request_t scan_request_ = WIFI_REQ_OK;
    uint32_t join_id_ = 0;
    bool scan_wanted_ = false, secured_ = false;
};
}
