// Colours and widget helpers shared by the Settings pages.
#pragma once
#include <cstdint>
#include <cstring>
#include "lvgl.h"
#include "ui_fonts.h"

namespace settings_ui {
constexpr uint32_t BACKGROUND = 0xf3f6fb, INK = 0x1d2b42, MUTED = 0x78859a, ACCENT = 0x376df6;
constexpr int CONTENT_W = 248;

inline lv_obj_t *label(lv_obj_t *parent, const char *text, int x, int y, int width,
                       const lv_font_t *font = &ui_font_16, uint32_t color = INK)
{
    auto *obj = lv_label_create(parent);
    lv_obj_set_pos(obj, x, y);
    lv_obj_set_width(obj, width);
    lv_obj_set_style_text_font(obj, font, 0);
    lv_obj_set_style_text_color(obj, lv_color_hex(color), 0);
    lv_label_set_text(obj, text);
    lv_obj_remove_flag(obj, LV_OBJ_FLAG_CLICKABLE);
    return obj;
}

inline lv_obj_t *box(lv_obj_t *parent, int x, int y, int w, int h)
{
    auto *obj = lv_obj_create(parent);
    lv_obj_remove_style_all(obj);
    lv_obj_set_pos(obj, x, y); lv_obj_set_size(obj, w, h);
    lv_obj_set_style_bg_color(obj, lv_color_white(), 0);
    lv_obj_set_style_bg_opa(obj, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(obj, 14, 0);
    lv_obj_remove_flag(obj, static_cast<lv_obj_flag_t>(LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE));
    return obj;
}

inline lv_obj_t *button(lv_obj_t *parent, const char *text, int x, int y, int w, int h,
                        int action, lv_event_cb_t callback, void *context, bool primary = false)
{
    auto *obj = box(parent, x, y, w, h);
    lv_obj_add_flag(obj, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_bg_color(obj, lv_color_hex(primary ? ACCENT : 0xffffff), 0);
    lv_obj_set_style_bg_color(obj, lv_color_hex(primary ? 0x2555d5 : 0xe4ebf7), LV_STATE_PRESSED);
    lv_obj_set_style_opa(obj, LV_OPA_40, LV_STATE_DISABLED);
    lv_obj_set_user_data(obj, reinterpret_cast<void *>(static_cast<intptr_t>(action)));
    lv_obj_add_event_cb(obj, callback, LV_EVENT_CLICKED, context);
    if (text) {
        auto *caption = label(obj, text, 0, 0, w, &ui_font_16, primary ? 0xffffff : INK);
        lv_obj_set_style_text_align(caption, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_center(caption);
    }
    return obj;
}

inline void set_text(lv_obj_t *obj, const char *text)
{
    if (obj && std::strcmp(lv_label_get_text(obj), text)) lv_label_set_text(obj, text);
}
inline void enabled(lv_obj_t *obj, bool value)
{
    if (value) lv_obj_remove_state(obj, LV_STATE_DISABLED);
    else lv_obj_add_state(obj, LV_STATE_DISABLED);
}
}
