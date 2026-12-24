#include "WifiSetup.hpp"
#include "settings_widgets.hpp"
#include <cstdio>
#include <cstring>

using namespace settings_ui;

namespace {
/* NETWORK_ROW is last: the row index is added to it. */
enum Action { SCAN_AGAIN = 1, OTHER_NETWORK, OPEN_CURRENT, ASK_FORGET, FORGET, KEEP, JOIN_OPEN, LEAVE, RETRY, NETWORK_ROW };
constexpr int ROW_H = 48, BUTTON_H = 44;
const lv_font_t *const SSID_FONT = &ui_font_cjk_16;

void wipe(void *secret, size_t length)
{
    volatile uint8_t *bytes = static_cast<volatile uint8_t *>(secret);
    while (length--) *bytes++ = 0;
}

wifi_manager_snapshot_t manager_snapshot()
{
    wifi_manager_snapshot_t wifi;
    wifi_manager_get_snapshot(&wifi);
    return wifi;
}

/* The network the station is set to, or else the saved one. */
const char *current_network(const wifi_manager_snapshot_t &wifi)
{
    if (wifi.ssid[0]) return wifi.ssid;
    return wifi.credentials_saved ? wifi.saved_ssid : "";
}

bool is_saved(const wifi_manager_snapshot_t &wifi, const char *ssid)
{
    return wifi.credentials_saved && !std::strcmp(wifi.saved_ssid, ssid);
}

ui_text_id_t network_state(const wifi_manager_snapshot_t &wifi, const char *ssid)
{
    if (!std::strcmp(wifi.ssid, ssid)) {
        if (wifi.radio_off) return TXT_WIFI_OFF;
        if (wifi.connected) return TXT_WIFI_CONNECTED;
        if (wifi.connecting) return TXT_WIFI_CONNECTING;
    }
    return TXT_WIFI_SAVED;
}

ui_text_id_t refusal_text(wifi_request_t request)
{
    if (request == WIFI_REQ_BUSY) return TXT_WIFI_BUSY;
    if (request == WIFI_REQ_NOT_READY) return TXT_WIFI_NOT_READY;
    return TXT_WIFI_FAILED;
}

lv_obj_t *centered_label(lv_obj_t *parent, const char *text, const lv_font_t *font, uint32_t color)
{
    auto *obj = label(parent, text, 0, 0, CONTENT_W, font, color);
    lv_obj_set_style_text_align(obj, LV_TEXT_ALIGN_CENTER, 0);
    return obj;
}

/* One line, cut with dots: LVGL needs a fixed height for that. */
lv_obj_t *ssid_label(lv_obj_t *parent, const char *ssid, int y, int width, uint32_t color = INK)
{
    char shown[33];
    wifi_rules_display_ssid(shown, ssid);
    auto *obj = label(parent, shown, 12, y, width, SSID_FONT, color);
    lv_obj_set_height(obj, lv_font_get_line_height(SSID_FONT));
    lv_label_set_long_mode(obj, LV_LABEL_LONG_DOT);
    return obj;
}

void signal_bars(lv_obj_t *parent, int x, int rssi)
{
    const int level = rssi >= -55 ? 4 : rssi >= -67 ? 3 : rssi >= -75 ? 2 : 1;
    for (int i = 0; i < 4; ++i) {
        const int height = 5 + i * 3;
        auto *bar = box(parent, x + i * 5, 31 - height, 3, height);
        lv_obj_set_style_radius(bar, 1, 0);
        lv_obj_set_style_bg_color(bar, lv_color_hex(i < level ? INK : 0xd5dbe7), 0);
    }
}

/* Montserrat has no lock symbol: a ring for the shackle, a block over its lower half. */
void lock_icon(lv_obj_t *parent, int x)
{
    auto *shackle = box(parent, x + 1, 15, 8, 12);
    lv_obj_set_style_bg_opa(shackle, LV_OPA_TRANSP, 0);
    lv_obj_set_style_radius(shackle, 4, 0);
    lv_obj_set_style_border_width(shackle, 2, 0);
    lv_obj_set_style_border_color(shackle, lv_color_hex(MUTED), 0);
    auto *block = box(parent, x, 22, 10, 9);
    lv_obj_set_style_radius(block, 2, 0);
    lv_obj_set_style_bg_color(block, lv_color_hex(MUTED), 0);
}
}

namespace esp_brookesia::apps {
void WifiSetup::open(lv_obj_t *overlay, lv_obj_t *body, lv_obj_t *title)
{
    overlay_ = overlay;
    body_ = body;
    title_ = title;
    status_ = retry_ = scan_again_ = state_ = nullptr;
    set_text(title_, "Wi-Fi");
    scan_wanted_ = true;
    show_list();
}

void WifiSetup::close()
{
    if (!body_) return;
    if (view_ == JOINING) wifi_manager_cancel_join();
    keyboard_.close();
    view_ = LIST;
    overlay_ = body_ = title_ = status_ = retry_ = scan_again_ = state_ = nullptr;
}

void WifiSetup::suspend()
{
    if (body_ && view_ != LIST) return_to_list();
}

bool WifiSetup::back()
{
    if (view_ == LIST) return false;
    if (view_ == FORGET_CONFIRM) show_details();
    else leave_flow();
    return true;
}

void WifiSetup::leave_flow()
{
    return_to_list();
    refresh();
}

/* Ends the step in progress. Starts nothing: a wanted scan waits for refresh(). */
void WifiSetup::return_to_list()
{
    if (view_ == JOINING) wifi_manager_cancel_join();
    keyboard_.close();
    view_ = LIST;
    build_list();
}

void WifiSetup::start_scan()
{
    scan_wanted_ = false;
    scan_request_ = wifi_manager_request_scan();
}

void WifiSetup::clear()
{
    lv_obj_clean(body_);
    lv_obj_scroll_to_y(body_, 0, LV_ANIM_OFF);
    status_ = retry_ = scan_again_ = state_ = nullptr;
}

void WifiSetup::show_list()
{
    view_ = LIST;
    build_list();
    refresh();
}

void WifiSetup::build_list()
{
    const int32_t scroll = status_ ? lv_obj_get_scroll_y(body_) : 0;
    clear();
    wifi_manager_get_scan_snapshot(&scan_);
    const auto wifi = manager_snapshot();
    std::snprintf(current_, sizeof(current_), "%s", current_network(wifi));

    auto *list = box(body_, 0, 0, CONTENT_W, LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(list, LV_OPA_TRANSP, 0);
    lv_obj_set_flex_flow(list, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(list, 6, 0);
    centered_label(list, tr(TXT_WIFI_BAND_HINT), &ui_font_12, MUTED);
    if (current_[0]) add_current_row(list, network_state(wifi, current_));
    status_ = centered_label(list, "", &ui_font_14, MUTED);
    for (unsigned i = 0; i < scan_.count; ++i) {
        if (std::strcmp(scan_.networks[i].ssid, current_)) add_network_row(list, i);
    }
    retry_ = button(list, tr(TXT_TRY_AGAIN), 0, 0, CONTENT_W, BUTTON_H, SCAN_AGAIN, event, this, true);
    button(list, tr(TXT_WIFI_OTHER_NETWORK), 0, 0, CONTENT_W, BUTTON_H, OTHER_NETWORK, event, this);
    scan_again_ = button(list, tr(TXT_WIFI_SCAN_AGAIN), 0, 0, CONTENT_W, BUTTON_H, SCAN_AGAIN, event, this);
    update_list_status();

    lv_obj_update_layout(body_);
    lv_obj_scroll_by_bounded(body_, 0, -scroll, LV_ANIM_OFF);
}

void WifiSetup::add_current_row(lv_obj_t *list, ui_text_id_t state)
{
    auto *row = button(list, nullptr, 0, 0, CONTENT_W, ROW_H, OPEN_CURRENT, event, this);
    lv_obj_set_style_border_width(row, 2, 0);
    lv_obj_set_style_border_color(row, lv_color_hex(ACCENT), 0);
    ssid_label(row, current_, 4, 220);
    state_ = label(row, tr(state), 12, 27, 220, &ui_font_12, ACCENT);
}

void WifiSetup::add_network_row(lv_obj_t *list, unsigned index)
{
    const wifi_network_t &network = scan_.networks[index];
    auto *row = button(list, nullptr, 0, 0, CONTENT_W, ROW_H, NETWORK_ROW + index, event, this);
    ssid_label(row, network.ssid, network.supported ? 14 : 4, 166, network.supported ? INK : MUTED);
    if (!network.open) lock_icon(row, 188);
    signal_bars(row, 214, network.rssi);
    if (!network.supported) {
        label(row, tr(TXT_WIFI_NOT_SUPPORTED), 12, 27, 166, &ui_font_12, MUTED);
        lv_obj_remove_flag(row, LV_OBJ_FLAG_CLICKABLE);
    }
}

void WifiSetup::update_list_status()
{
    const char *text = nullptr;
    bool can_retry = false;
    if (scan_wanted_ || scan_.running) {
        text = tr(TXT_WIFI_SEARCHING);
    } else if (scan_request_ != WIFI_REQ_OK) {
        text = tr(refusal_text(scan_request_));
        can_retry = true;
    } else if (scan_.error) {
        text = tr(TXT_WIFI_SEARCH_FAILED);
        can_retry = true;
    } else if (!scan_.count) {
        text = tr(TXT_WIFI_NO_NETWORKS);
    }
    set_text(status_, text ? text : "");
    lv_obj_set_flag(status_, LV_OBJ_FLAG_HIDDEN, !text);
    lv_obj_set_flag(retry_, LV_OBJ_FLAG_HIDDEN, !can_retry);
    lv_obj_set_flag(scan_again_, LV_OBJ_FLAG_HIDDEN, can_retry); /* the same action */
}

void WifiSetup::refresh()
{
    if (!body_) return;
    const auto wifi = manager_snapshot();
    switch (view_) {
    case LIST: {
        /* A cancelled join still runs until the network worker has handled it. */
        if (scan_wanted_ && wifi.join_state != WIFI_JOIN_CONNECTING && wifi.join_state != WIFI_JOIN_GETTING_IP) {
            start_scan();
        }
        const uint32_t built_revision = scan_.revision;
        wifi_manager_get_scan_snapshot(&scan_);
        /* A scan that runs, or ended since the list was built, is not a refusal. */
        if (scan_.running || scan_.revision != built_revision) scan_request_ = WIFI_REQ_OK;
        if (scan_.revision != built_revision || std::strcmp(current_, current_network(wifi))) {
            build_list();
            return;
        }
        update_list_status();
        if (state_) set_text(state_, tr(network_state(wifi, current_)));
        break;
    }
    case DETAILS:
    case FORGET_CONFIRM:
        if (std::strcmp(wifi.ssid, ssid_) && !is_saved(wifi, ssid_)) show_list();
        else if (view_ == DETAILS) set_text(state_, tr(network_state(wifi, ssid_)));
        break;
    case JOINING: follow_join(wifi); break;
    case KEYBOARD:
    case OPEN_WARNING:
    case RESULT: break;
    }
}

void WifiSetup::follow_join(const wifi_manager_snapshot_t &wifi)
{
    if (wifi.join_id != join_id_) return;
    switch (wifi.join_state) {
    case WIFI_JOIN_CONNECTING: set_text(state_, tr(TXT_WIFI_CONNECTING)); break;
    case WIFI_JOIN_GETTING_IP: set_text(state_, tr(TXT_WIFI_GETTING_IP)); break;
    case WIFI_JOIN_OK:
        keyboard_.close();
        show_result(wifi.join_saved ? TXT_WIFI_CONNECTED : TXT_WIFI_NOT_SAVED);
        break;
    case WIFI_JOIN_FAILED: show_join_error(wifi.join_error); break;
    case WIFI_JOIN_IDLE: leave_flow(); break;
    }
}

/* A page about ssid_: its name, one message and up to two buttons. */
void WifiSetup::show_step(View view, ui_text_id_t message)
{
    view_ = view;
    clear();
    char shown[33];
    wifi_rules_display_ssid(shown, ssid_);
    auto *name = centered_label(body_, shown, SSID_FONT, INK);
    lv_obj_set_y(name, 4);
    /* At most two lines, then dots: a third would cover the message. */
    lv_obj_set_style_max_height(name, 2 * lv_font_get_line_height(SSID_FONT), 0);
    lv_label_set_long_mode(name, LV_LABEL_LONG_DOT);
    state_ = centered_label(body_, tr(message), &ui_font_16, MUTED);
    lv_obj_set_y(state_, 52);
}

void WifiSetup::add_step_button(ui_text_id_t text, int slot, int action, bool primary)
{
    button(body_, tr(text), 0, 100 + slot * 50, CONTENT_W, BUTTON_H, action, event, this, primary);
}

void WifiSetup::show_details()
{
    show_step(DETAILS, network_state(manager_snapshot(), ssid_));
    add_step_button(TXT_WIFI_FORGET, 0, ASK_FORGET);
}

void WifiSetup::show_open_warning()
{
    show_step(OPEN_WARNING, TXT_WIFI_OPEN_WARNING);
    add_step_button(TXT_WIFI_CONNECT, 0, JOIN_OPEN, true);
    add_step_button(TXT_CANCEL, 1, LEAVE);
}

void WifiSetup::show_joining()
{
    show_step(JOINING, TXT_WIFI_CONNECTING);
    add_step_button(TXT_CANCEL, 1, LEAVE);
}

/* Without retry_text there is nothing to repeat and the only button is Done. */
void WifiSetup::show_result(ui_text_id_t message, ui_text_id_t retry_text)
{
    show_step(RESULT, message);
    if (retry_text == TXT_COUNT) {
        add_step_button(TXT_DONE, 0, LEAVE, true);
        return;
    }
    add_step_button(retry_text, 0, RETRY, true);
    add_step_button(retry_text == TXT_WIFI_EDIT_PASSWORD ? TXT_CANCEL : TXT_BACK, 1, LEAVE);
}

void WifiSetup::show_join_error(wifi_join_error_t error)
{
    switch (error) {
    case WIFI_JOIN_ERR_PASSWORD: show_result(TXT_WIFI_WRONG_PASSWORD, TXT_WIFI_EDIT_PASSWORD); return;
    case WIFI_JOIN_ERR_NOT_FOUND: show_result(TXT_WIFI_NOT_FOUND, TXT_TRY_AGAIN); return;
    case WIFI_JOIN_ERR_SECURITY: show_result(TXT_WIFI_SECURITY, TXT_TRY_AGAIN); return;
    case WIFI_JOIN_ERR_NO_IP: show_result(TXT_WIFI_NO_ADDRESS, TXT_TRY_AGAIN); return;
    default: show_result(TXT_WIFI_FAILED, TXT_TRY_AGAIN); return;
    }
}

void WifiSetup::choose(unsigned index)
{
    const wifi_network_t &network = scan_.networks[index];
    std::snprintf(ssid_, sizeof(ssid_), "%s", network.ssid);
    secured_ = !network.open;
    if (is_saved(manager_snapshot(), ssid_)) show_details();
    else if (secured_) open_keyboard(WifiKeyboard::Purpose::PASSWORD);
    else show_open_warning();
}

void WifiSetup::open_keyboard(WifiKeyboard::Purpose purpose)
{
    purpose_ = purpose;
    const bool name = purpose == WifiKeyboard::Purpose::NAME;
    char shown[33];
    wifi_rules_display_ssid(shown, ssid_);
    if (keyboard_.open(overlay_, purpose, name ? tr(TXT_WIFI_NETWORK_NAME) : shown,
                       tr(name ? TXT_WIFI_NEXT : TXT_WIFI_CONNECT),
                       name ? submit_name : submit_password, cancel_keyboard, this)) {
        view_ = KEYBOARD;
    } else {
        show_result(TXT_WIFI_NO_KEYBOARD, TXT_TRY_AGAIN);
    }
}

/* The keyboard is only hidden: it keeps the one copy of the password for a retry. */
void WifiSetup::join(const char *password)
{
    wifi_credentials_t credentials = {};
    const size_t length = std::strlen(password);
    std::memcpy(credentials.ssid, ssid_, std::strlen(ssid_));
    if (length < sizeof(credentials.password)) std::memcpy(credentials.password, password, length);
    const wifi_request_t request = wifi_manager_join(&credentials, &join_id_);
    wipe(&credentials, sizeof(credentials));

    if (keyboard_.is_open()) keyboard_.hide();
    scan_wanted_ = true; /* for the next visit of the list */
    if (request == WIFI_REQ_OK) show_joining();
    else show_result(refusal_text(request), TXT_TRY_AGAIN);
}

void WifiSetup::retry()
{
    if (keyboard_.is_open()) {
        keyboard_.show();
        view_ = KEYBOARD;
    } else if (secured_) {
        open_keyboard(purpose_);
    } else {
        join("");
    }
}

void WifiSetup::forget()
{
    const wifi_request_t request = wifi_manager_forget();
    if (request == WIFI_REQ_OK) show_list();
    else show_result(refusal_text(request));
}

void WifiSetup::submit_name(void *context, const char *text)
{
    auto *setup = static_cast<WifiSetup *>(context);
    const size_t length = std::strlen(text);
    if (!length || length >= sizeof(setup->ssid_)) return;
    std::snprintf(setup->ssid_, sizeof(setup->ssid_), "%s", text);
    setup->open_keyboard(WifiKeyboard::Purpose::OPTIONAL_PASSWORD);
}

void WifiSetup::submit_password(void *context, const char *text)
{
    auto *setup = static_cast<WifiSetup *>(context);
    if (text[0]) {
        setup->join(text);
        return;
    }
    /* Only a hidden network can be submitted empty: it is open, like a row without a lock. */
    setup->secured_ = false;
    setup->keyboard_.close();
    setup->show_open_warning();
}

/* Also called for an idle keyboard that is hidden behind a join or its result. */
void WifiSetup::cancel_keyboard(void *context)
{
    auto *setup = static_cast<WifiSetup *>(context);
    if (setup->view_ == KEYBOARD) setup->leave_flow();
    else setup->keyboard_.close();
}

void WifiSetup::event(lv_event_t *e)
{
    auto *setup = static_cast<WifiSetup *>(lv_event_get_user_data(e));
    auto *target = static_cast<lv_obj_t *>(lv_event_get_target(e));
    const int action = static_cast<int>(reinterpret_cast<intptr_t>(lv_obj_get_user_data(target)));
    switch (action) {
    case SCAN_AGAIN: setup->start_scan(); setup->refresh(); break;
    case OTHER_NETWORK:
        setup->ssid_[0] = '\0';
        setup->secured_ = true; /* a retry goes through the keyboard, even with an empty password */
        setup->open_keyboard(WifiKeyboard::Purpose::NAME);
        break;
    case OPEN_CURRENT:
        std::snprintf(setup->ssid_, sizeof(setup->ssid_), "%s", setup->current_);
        setup->show_details();
        break;
    case ASK_FORGET:
        setup->show_step(FORGET_CONFIRM, TXT_WIFI_FORGET_ASK);
        setup->add_step_button(TXT_WIFI_FORGET, 0, FORGET, true);
        setup->add_step_button(TXT_CANCEL, 1, KEEP);
        break;
    case FORGET: setup->forget(); break;
    case KEEP: setup->show_details(); break;
    case JOIN_OPEN: setup->join(""); break;
    case LEAVE: setup->leave_flow(); break;
    case RETRY: setup->retry(); break;
    default: setup->choose(action - NETWORK_ROW); break;
    }
}
}
