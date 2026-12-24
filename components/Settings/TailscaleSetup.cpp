#include "TailscaleSetup.hpp"
#include "settings_widgets.hpp"
#include "ui_text.h"
#include <cstdio>
#include <cstring>

using namespace settings_ui;

namespace {
enum Action { SWITCH = 1, ASK_LOGOUT, LOGOUT, KEEP };
constexpr int QR_SIZE = 186, BUTTON_H = 44;
constexpr uint32_t DANGER = 0xc8372d;

ui_text_id_t state_text(tailscale_state_t state)
{
    switch (state) {
    case TAILSCALE_OFF: return TXT_TS_OFF;
    case TAILSCALE_WAITING_WIFI: return TXT_WEATHER_WAIT_WIFI;
    case TAILSCALE_STARTING: return TXT_WIFI_CONNECTING;
    case TAILSCALE_NEEDS_LOGIN: return TXT_TS_LOGIN_NEEDED;
    case TAILSCALE_CONNECTED: return TXT_WIFI_CONNECTED;
    case TAILSCALE_STOPPING: return TXT_TS_STOPPING;
    case TAILSCALE_NO_SPACE: return TXT_TS_NO_SPACE;
    case TAILSCALE_NO_MEMORY: return TXT_TS_NO_MEMORY;
    case TAILSCALE_REJECTED: return TXT_TS_REJECTED;
    case TAILSCALE_ERROR: break;
    }
    return TXT_TS_ERROR;
}

lv_obj_t *centered_label(lv_obj_t *parent, const char *text, const lv_font_t *font, uint32_t color)
{
    auto *obj = label(parent, text, 0, 0, CONTENT_W, font, color);
    lv_obj_set_style_text_align(obj, LV_TEXT_ALIGN_CENTER, 0);
    return obj;
}

/* One line, cut with dots: LVGL needs a fixed height for that. */
void one_line(lv_obj_t *obj, const lv_font_t *font)
{
    lv_obj_set_height(obj, lv_font_get_line_height(font));
    lv_label_set_long_mode(obj, LV_LABEL_LONG_DOT);
}

void value_row(lv_obj_t *list, const char *name, const char *value)
{
    auto *row = box(list, 0, 0, CONTENT_W, 44);
    label(row, name, 12, 14, 70, &ui_font_14, MUTED);
    auto *text = label(row, value, 86, 14, 150, &ui_font_14);
    lv_obj_set_style_text_align(text, LV_TEXT_ALIGN_RIGHT, 0);
    one_line(text, &ui_font_14);
}
}

namespace esp_brookesia::apps {
void TailscaleSetup::open(lv_obj_t *body)
{
    body_ = body;
    confirm_ = false;
    tailscale_service_snapshot(&shown_);
    build();
}

void TailscaleSetup::close()
{
    body_ = nullptr;
    confirm_ = false;
}

void TailscaleSetup::refresh()
{
    if (!body_ || confirm_) return;
    tailscale_snapshot_t now;
    tailscale_service_snapshot(&now);
    if (!std::memcmp(&now, &shown_, sizeof(now))) return;
    /* A new state starts at the top, where the login code is. */
    const int32_t scroll = now.state == shown_.state ? lv_obj_get_scroll_y(body_) : 0;
    shown_ = now;
    build();
    lv_obj_scroll_by_bounded(body_, 0, -scroll, LV_ANIM_OFF);
}

bool TailscaleSetup::back()
{
    if (!confirm_) return false;
    confirm_ = false;
    build();
    return true;
}

void TailscaleSetup::build()
{
    lv_obj_clean(body_);
    lv_obj_scroll_to_y(body_, 0, LV_ANIM_OFF);
    if (confirm_) build_confirm();
    else build_page();
    lv_obj_update_layout(body_);
}

void TailscaleSetup::build_page()
{
    auto *list = box(body_, 0, 0, CONTENT_W, LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(list, LV_OPA_TRANSP, 0);
    lv_obj_set_flex_flow(list, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(list, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_row(list, 6, 0);
    if (shown_.state == TAILSCALE_NEEDS_LOGIN) add_login_code(list);

    auto *row = box(list, 0, 0, CONTENT_W, 44);
    label(row, "Tailscale", 12, 12, 150, &ui_font_16);
    auto *toggle = lv_switch_create(row);
    lv_obj_set_pos(toggle, 182, 9); lv_obj_set_size(toggle, 52, 26);
    lv_obj_set_style_bg_color(toggle, lv_color_hex(ACCENT), static_cast<lv_style_selector_t>(LV_PART_INDICATOR) | LV_STATE_CHECKED);
    lv_obj_remove_flag(toggle, LV_OBJ_FLAG_GESTURE_BUBBLE);
    if (shown_.enabled) lv_obj_add_state(toggle, LV_STATE_CHECKED);
    lv_obj_set_user_data(toggle, reinterpret_cast<void *>(SWITCH));
    lv_obj_add_event_cb(toggle, event, LV_EVENT_VALUE_CHANGED, this);

    const ui_text_id_t state = shown_.relay_down ? TXT_TS_NO_RELAY : state_text(shown_.state);
    centered_label(list, tr(state), &ui_font_14, MUTED);
    if (shown_.state == TAILSCALE_CONNECTED) add_connection(list);
    if (shown_.state == TAILSCALE_CONNECTED || shown_.state == TAILSCALE_NEEDS_LOGIN)
        centered_label(list, tr(TXT_TS_EXPIRY_HINT), &ui_font_12, MUTED);
    button(list, tr(TXT_TS_LOGOUT), 0, 0, CONTENT_W, BUTTON_H, ASK_LOGOUT, event, this);
}

/* Dark on light with a quiet zone, so that a phone reads it on the first try. */
void TailscaleSetup::add_login_code(lv_obj_t *list)
{
    auto *code = lv_qrcode_create(list);
    lv_qrcode_set_size(code, QR_SIZE);
    lv_qrcode_set_dark_color(code, lv_color_black());
    lv_qrcode_set_light_color(code, lv_color_white());
    lv_qrcode_set_quiet_zone(code, true);
    lv_qrcode_set_data(code, shown_.login_url);
    centered_label(list, tr(TXT_TS_SCAN), &ui_font_12, INK);
}

void TailscaleSetup::add_connection(lv_obj_t *list)
{
    value_row(list, tr(TXT_TS_ADDRESS), shown_.address);
    value_row(list, tr(TXT_TS_DEVICE), shown_.device_name);
    char count[48];
    std::snprintf(count, sizeof(count), tr(TXT_TS_PEERS), shown_.peer_count);
    centered_label(list, count, &ui_font_14, INK);
    for (int i = 0; i < shown_.peer_count && i < TAILSCALE_PEER_NAMES; ++i) {
        const tailscale_peer_t &peer = shown_.peers[i];
        auto *name = centered_label(list, peer.name, &ui_font_14, peer.online ? ACCENT : MUTED);
        one_line(name, &ui_font_14);
    }
}

void TailscaleSetup::build_confirm()
{
    auto *question = centered_label(body_, tr(TXT_TS_LOGOUT_ASK), &ui_font_14, INK);
    lv_obj_set_y(question, 8);
    auto *logout = button(body_, tr(TXT_TS_LOGOUT), 0, 102, CONTENT_W, BUTTON_H, LOGOUT, event, this, true);
    lv_obj_set_style_bg_color(logout, lv_color_hex(DANGER), 0);
    lv_obj_set_style_bg_color(logout, lv_color_hex(0x9f2820), LV_STATE_PRESSED);
    button(body_, tr(TXT_CANCEL), 0, 152, CONTENT_W, BUTTON_H, KEEP, event, this);
}

void TailscaleSetup::event(lv_event_t *e)
{
    auto *setup = static_cast<TailscaleSetup *>(lv_event_get_user_data(e));
    auto *target = static_cast<lv_obj_t *>(lv_event_get_target(e));
    switch (static_cast<int>(reinterpret_cast<intptr_t>(lv_obj_get_user_data(target)))) {
    case SWITCH: tailscale_service_enable(lv_obj_has_state(target, LV_STATE_CHECKED)); break;
    case ASK_LOGOUT: setup->confirm_ = true; setup->build(); break;
    case LOGOUT: tailscale_service_logout(); setup->back(); break;
    case KEEP: setup->back(); break;
    default: break;
    }
}
}
