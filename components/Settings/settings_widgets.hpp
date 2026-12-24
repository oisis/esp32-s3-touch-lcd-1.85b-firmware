// Colours and widget helpers shared by the Settings pages.
#pragma once
#include <cstdint>
#include <cstring>
#include "lvgl.h"
#include "ui_fonts.h"
#include "ui_theme.h"

namespace settings_ui {
using namespace ui_theme;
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
    lv_obj_set_style_bg_color(obj, lv_color_hex(PANEL), 0);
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
    lv_obj_set_style_bg_color(obj, lv_color_hex(primary ? ACCENT : PANEL), 0);
    lv_obj_set_style_bg_color(obj, lv_color_hex(primary ? ACCENT_PRESSED : PANEL_PRESSED), LV_STATE_PRESSED);
    lv_obj_set_style_opa(obj, LV_OPA_40, LV_STATE_DISABLED);
    lv_obj_set_user_data(obj, reinterpret_cast<void *>(static_cast<intptr_t>(action)));
    lv_obj_add_event_cb(obj, callback, LV_EVENT_CLICKED, context);
    if (text) {
        auto *caption = label(obj, text, 0, 0, w, ui_font_fitting(text, w - 16, 1), primary ? 0xffffff : INK);
        lv_obj_set_style_text_align(caption, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_center(caption);
    }
    return obj;
}

// A name on the left and its value on the right, in one row.
inline lv_obj_t *value_row(lv_obj_t *parent, const char *name, const char *value, int y = 0)
{
    constexpr int HEIGHT = 48, PAD = 12, GAP = 8;
    auto *row = box(parent, 0, y, CONTENT_W, HEIGHT);
    const auto *font = ui_font_fitting(name, 110, 1);
    lv_point_t size;
    lv_text_get_size(&size, name, font, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
    label(row, name, PAD, (HEIGHT - lv_font_get_line_height(font)) / 2, size.x, font, MUTED);
    const int x = PAD + size.x + GAP, width = CONTENT_W - PAD - x;
    font = ui_font_fitting(value, width, 1);
    auto *text = label(row, value, x, (HEIGHT - lv_font_get_line_height(font)) / 2, width, font);
    lv_obj_set_style_text_align(text, LV_TEXT_ALIGN_RIGHT, 0);
    // Too long even in the smallest font: cut with dots, which needs a fixed height.
    lv_obj_set_height(text, lv_font_get_line_height(font));
    lv_label_set_long_mode(text, LV_LABEL_LONG_DOT);
    return text;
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
