// Round-screen Wi-Fi keyboard: title, text field and a button matrix laid out by wifi_keymap.
#include "WifiKeyboard.hpp"
#include "ui_fonts.h"
#include "ui_text.h"
#include "ui_theme.h"
#include <cstdio>
#include <cstring>

namespace {
using namespace ui_theme;
constexpr ThemeColor PRESSED{0xc9d8f8, 0x3a4c78}, KEY_OFF{0xe2e9f5, 0x171f2f}, KEY_OFF_INK{0xa9b3c4, 0x5d6980};
constexpr int SCREEN = 360;
constexpr int TITLE_Y = 18, TITLE_W = 150;
constexpr int FIELD_X = 70, FIELD_Y = 40, FIELD_W = 220, FIELD_H = 44;
constexpr int TEXT_X = 12, EYE_W = 44, CURSOR_W = 2, CURSOR_ROOM = 4;
constexpr int PREVIEW_W = 56, PREVIEW_H = 60, PREVIEW_LIFT = 68, PREVIEW_MIN_X = 40;
constexpr uint32_t IDLE_MS = 2 * 60 * 1000, REVEAL_MS = 1000;
constexpr size_t NAME_MAX_LENGTH = 32;
constexpr char BULLET[] = "\xE2\x80\xA2";
const lv_font_t *const FIELD_FONT = &lv_font_montserrat_18;

lv_obj_t *box(lv_obj_t *parent, int x, int y, int w, int h)
{
    auto *obj = lv_obj_create(parent);
    lv_obj_remove_style_all(obj);
    lv_obj_set_pos(obj, x, y); lv_obj_set_size(obj, w, h);
    lv_obj_remove_flag(obj, static_cast<lv_obj_flag_t>(LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE));
    return obj;
}

void fill(lv_obj_t *obj, uint32_t color, int radius)
{
    lv_obj_set_style_bg_color(obj, lv_color_hex(color), 0);
    lv_obj_set_style_bg_opa(obj, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(obj, radius, 0);
}

lv_obj_t *label(lv_obj_t *parent, const lv_font_t *font, uint32_t color)
{
    auto *obj = lv_label_create(parent);
    lv_obj_set_style_text_font(obj, font, 0);
    lv_obj_set_style_text_color(obj, lv_color_hex(color), 0);
    return obj;
}

const lv_font_t *key_font(wifi_button_kind_t kind)
{
    switch (kind) {
    case WIFI_BUTTON_CHAR:
    case WIFI_BUTTON_BACKSPACE: return &ui_font_22; // also measures the translated captions
    case WIFI_BUTTON_SHIFT:
    case WIFI_BUTTON_LAYER: return &lv_font_montserrat_12; // 40 px keys
    default: return &ui_font_16;
    }
}

// Characters and command keys act on release, so sliding off cancels them; only backspace repeats.
uint32_t key_ctrl(wifi_button_kind_t kind)
{
    switch (kind) {
    case WIFI_BUTTON_SPACER: return LV_BUTTONMATRIX_CTRL_HIDDEN;
    case WIFI_BUTTON_BACKSPACE: return 0;
    default: return LV_BUTTONMATRIX_CTRL_CLICK_TRIG | LV_BUTTONMATRIX_CTRL_NO_REPEAT;
    }
}

// Volatile writes, so that the compiler cannot drop them.
void erase(volatile char *text, size_t length)
{
    while (length--) *text++ = 0;
}
}

namespace esp_brookesia::apps {
WifiKeyboard::~WifiKeyboard() { close(); }

bool WifiKeyboard::open(lv_obj_t *parent, Purpose purpose, const char *title, const char *submit_text,
                        Submit submit, Cancel cancel, void *context)
{
    close();
    if (!parent || !title || !submit_text || !submit || !cancel) return false;
    purpose_ = purpose;
    submit_ = submit;
    cancel_ = cancel;
    context_ = context;
    keys_ = {};
    plain_ = purpose == Purpose::NAME;
    std::snprintf(submit_text_, sizeof(submit_text_), "%s", submit_text);

    overlay_ = box(parent, 0, 0, SCREEN, SCREEN);
    fill(overlay_, BACKGROUND, 0);
    // Unlike the other boxes, the overlay has to swallow touches meant for what it covers.
    lv_obj_add_flag(overlay_, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_remove_flag(overlay_, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_add_event_cb(overlay_, on_delete, LV_EVENT_DELETE, this);
    idle_ = lv_timer_create(on_idle, IDLE_MS, this);
    reveal_ = lv_timer_create(on_reveal, REVEAL_MS, this);
    if (!idle_ || !reveal_) { close(); return false; }
    lv_timer_pause(reveal_);

    create_header(title);
    create_matrix();
    create_preview();
    refresh();
    return true;
}

void WifiKeyboard::create_header(const char *title)
{
    // The CJK font, as in the scan list: network names are not limited to Latin.
    auto *caption = label(overlay_, &ui_font_cjk_16, INK);
    lv_obj_set_pos(caption, (SCREEN - TITLE_W) / 2, TITLE_Y);
    lv_obj_set_size(caption, TITLE_W, lv_font_get_line_height(&ui_font_cjk_16));
    lv_obj_set_style_text_align(caption, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_long_mode(caption, LV_LABEL_LONG_DOT);
    lv_label_set_text(caption, title);

    auto *frame = box(overlay_, FIELD_X, FIELD_Y, FIELD_W, FIELD_H);
    fill(frame, PANEL, 12);
    const bool has_eye = purpose_ != Purpose::NAME;
    const int view_w = FIELD_W - TEXT_X - (has_eye ? EYE_W : TEXT_X);
    const int line = lv_font_get_line_height(FIELD_FONT);
    view_ = box(frame, TEXT_X, (FIELD_H - line) / 2, view_w, line);
    field_ = label(view_, FIELD_FONT, INK);
    lv_label_set_text_static(field_, shown_);
    cursor_ = box(frame, TEXT_X, (FIELD_H - line) / 2, CURSOR_W, line);
    fill(cursor_, ACCENT, 0);
    if (!has_eye) return;

    auto *eye = box(frame, FIELD_W - EYE_W, 0, EYE_W, FIELD_H);
    lv_obj_set_style_radius(eye, 12, 0);
    lv_obj_set_style_bg_color(eye, lv_color_hex(PRESSED), LV_STATE_PRESSED);
    lv_obj_set_style_bg_opa(eye, LV_OPA_COVER, LV_STATE_PRESSED);
    lv_obj_add_flag(eye, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(eye, on_eye, LV_EVENT_CLICKED, this);
    eye_icon_ = label(eye, &ui_font_18, MUTED);
    lv_obj_center(eye_icon_);
}

void WifiKeyboard::create_matrix()
{
    matrix_ = lv_buttonmatrix_create(overlay_);
    lv_obj_remove_style_all(matrix_);
    lv_obj_set_pos(matrix_, WIFI_KEYMAP_X, WIFI_KEYMAP_Y);
    lv_obj_set_size(matrix_, WIFI_KEYMAP_WIDTH, WIFI_KEYMAP_HEIGHT);
    lv_obj_set_style_pad_all(matrix_, WIFI_KEYMAP_PAD, 0);
    lv_obj_set_style_pad_row(matrix_, WIFI_KEYMAP_PAD_ROW, 0);
    lv_obj_set_style_pad_column(matrix_, WIFI_KEYMAP_PAD_COLUMN, 0);
    lv_obj_remove_flag(matrix_, LV_OBJ_FLAG_GESTURE_BUBBLE);

    // Keys touch each other: a border in the background colour draws the gaps and keeps the touch area.
    lv_obj_set_style_border_width(matrix_, 2, LV_PART_ITEMS);
    lv_obj_set_style_border_color(matrix_, lv_color_hex(BACKGROUND), LV_PART_ITEMS);
    lv_obj_set_style_radius(matrix_, 10, LV_PART_ITEMS);
    lv_obj_set_style_bg_opa(matrix_, LV_OPA_COVER, LV_PART_ITEMS);
    lv_obj_set_style_bg_color(matrix_, lv_color_hex(PANEL), LV_PART_ITEMS);
    lv_obj_set_style_text_font(matrix_, key_font(WIFI_BUTTON_CHAR), LV_PART_ITEMS);
    lv_obj_set_style_text_color(matrix_, lv_color_hex(INK), LV_PART_ITEMS);
    // Checked marks Shift and a usable confirm key.
    constexpr lv_style_selector_t checked = LV_PART_ITEMS | static_cast<lv_style_selector_t>(LV_STATE_CHECKED);
    constexpr lv_style_selector_t pressed = LV_PART_ITEMS | static_cast<lv_style_selector_t>(LV_STATE_PRESSED);
    constexpr lv_style_selector_t disabled = LV_PART_ITEMS | static_cast<lv_style_selector_t>(LV_STATE_DISABLED);
    lv_obj_set_style_bg_color(matrix_, lv_color_hex(ACCENT), checked);
    lv_obj_set_style_text_color(matrix_, lv_color_white(), checked);
    lv_obj_set_style_bg_color(matrix_, lv_color_hex(PRESSED), pressed);
    lv_obj_set_style_text_color(matrix_, lv_color_hex(INK), pressed);
    lv_obj_set_style_bg_color(matrix_, lv_color_hex(KEY_OFF), disabled);
    lv_obj_set_style_text_color(matrix_, lv_color_hex(KEY_OFF_INK), disabled);

    lv_obj_add_flag(matrix_, LV_OBJ_FLAG_SEND_DRAW_TASK_EVENTS);
    lv_obj_add_event_cb(matrix_, on_key, LV_EVENT_VALUE_CHANGED, this);
    lv_obj_add_event_cb(matrix_, on_touch, LV_EVENT_ALL, this);
    lv_obj_add_event_cb(matrix_, on_key_draw, LV_EVENT_DRAW_TASK_ADDED, this);
}

// Own preview: the built-in popover is neither wider nor in a larger font, so the finger hides it.
void WifiKeyboard::create_preview()
{
    preview_ = box(overlay_, 0, 0, PREVIEW_W, PREVIEW_H);
    fill(preview_, PANEL, 14);
    lv_obj_set_style_border_width(preview_, 2, 0);
    lv_obj_set_style_border_color(preview_, lv_color_hex(ACCENT), 0);
    lv_obj_add_flag(preview_, LV_OBJ_FLAG_HIDDEN);
    preview_label_ = label(preview_, &lv_font_montserrat_32, INK);
    lv_label_set_text_static(preview_label_, preview_text_);
    lv_obj_center(preview_label_);
}

void WifiKeyboard::hide()
{
    if (!overlay_) return;
    drop_pending();
    hide_preview();
    stop_reveal();
    plain_ = purpose_ == Purpose::NAME;
    refresh();
    lv_obj_add_flag(overlay_, LV_OBJ_FLAG_HIDDEN);
}

void WifiKeyboard::show()
{
    if (!overlay_) return;
    lv_obj_remove_flag(overlay_, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_foreground(overlay_);
    arm_idle();
}

void WifiKeyboard::close()
{
    if (overlay_) lv_obj_delete(overlay_); // on_delete() does the rest
}

bool WifiKeyboard::is_open() const { return overlay_ != nullptr; }

// Also runs when the owner deletes a parent of the overlay.
void WifiKeyboard::release()
{
    drop_pending();
    if (idle_) lv_timer_delete(idle_);
    if (reveal_) lv_timer_delete(reveal_);
    idle_ = reveal_ = nullptr;
    wipe_text();
    overlay_ = matrix_ = view_ = field_ = cursor_ = eye_icon_ = preview_ = preview_label_ = nullptr;
}

void WifiKeyboard::wipe_text()
{
    wifi_password_wipe(&text_);
    erase(shown_, sizeof(shown_));
    erase(preview_text_, sizeof(preview_text_));
    revealing_ = false;
}

void WifiKeyboard::press(uint32_t index)
{
    if (pending_) return; // Cancel or confirm is already on its way
    const wifi_key_t key = wifi_keymap_press(&keys_, index);
    switch (key.action) {
    case WIFI_KEY_CHAR:
        if (purpose_ == Purpose::NAME && text_.length >= NAME_MAX_LENGTH) break;
        if (wifi_password_append(&text_, key.character)) {
            revealing_ = true;
            lv_timer_reset(reveal_);
            lv_timer_resume(reveal_);
        }
        break;
    case WIFI_KEY_BACKSPACE:
        wifi_password_backspace(&text_);
        stop_reveal();
        break;
    case WIFI_KEY_CANCEL: schedule(deliver_cancel); break;
    case WIFI_KEY_CONNECT:
        if (text_valid()) schedule(deliver_submit);
        break;
    case WIFI_KEY_NONE: break;
    }
    arm_idle();
    refresh();
}

bool WifiKeyboard::text_valid() const
{
    if (purpose_ == Purpose::NAME) return text_.length >= 1 && text_.length <= NAME_MAX_LENGTH;
    return wifi_password_valid(&text_, purpose_ == Purpose::OPTIONAL_PASSWORD);
}

void WifiKeyboard::refresh()
{
    refresh_keys();
    refresh_field();
}

// The number of buttons never changes, so this allocates nothing after the first call.
void WifiKeyboard::refresh_keys()
{
    const char *const *source = wifi_keymap_map(keys_.layer);
    lv_buttonmatrix_ctrl_t ctrl[WIFI_KEYMAP_BUTTONS];
    uint32_t index = 0;
    for (int i = 0; i < MAP_ENTRIES; ++i) {
        map_[i] = source[i];
        if (!source[i][0] || std::strcmp(source[i], "\n") == 0) continue;
        const wifi_button_t *button = wifi_keymap_button(index);
        uint32_t flags = key_ctrl(button->kind) | button->width;
        if (button->kind == WIFI_BUTTON_CONNECT) {
            map_[i] = submit_text_;
            flags |= text_valid() ? LV_BUTTONMATRIX_CTRL_CHECKED : LV_BUTTONMATRIX_CTRL_DISABLED;
        } else if (button->kind == WIFI_BUTTON_CANCEL) {
            map_[i] = tr(TXT_CANCEL);
        } else if (button->kind == WIFI_BUTTON_SPACE) {
            map_[i] = tr(TXT_KEY_SPACE);
        } else if (button->kind == WIFI_BUTTON_SHIFT && keys_.layer == WIFI_LAYER_UPPER) {
            if (keys_.caps_lock) map_[i] = "CAPS";
            flags |= LV_BUTTONMATRIX_CTRL_CHECKED;
        }
        ctrl[index++] = static_cast<lv_buttonmatrix_ctrl_t>(flags);
    }
    lv_buttonmatrix_set_map(matrix_, map_);
    lv_buttonmatrix_set_ctrl_map(matrix_, ctrl);
}

// Shows the end of the text, with the cursor after it.
void WifiKeyboard::refresh_field()
{
    erase(shown_, sizeof(shown_));
    char *out = shown_;
    for (size_t i = 0; i < text_.length; ++i) {
        if (plain_ || (revealing_ && i + 1 == text_.length)) {
            *out++ = text_.text[i];
        } else {
            std::memcpy(out, BULLET, BULLET_BYTES);
            out += BULLET_BYTES;
        }
    }
    lv_label_set_text_static(field_, shown_);

    lv_point_t size;
    lv_text_get_size(&size, shown_, FIELD_FONT, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
    const int room = lv_obj_get_style_width(view_, LV_PART_MAIN) - CURSOR_ROOM;
    lv_obj_set_x(field_, LV_MIN(0, room - size.x));
    lv_obj_set_x(cursor_, TEXT_X + LV_MIN(size.x, room) + 1);
    if (eye_icon_) lv_label_set_text_static(eye_icon_, plain_ ? LV_SYMBOL_EYE_CLOSE : LV_SYMBOL_EYE_OPEN);
}

void WifiKeyboard::show_preview(uint32_t index)
{
    const wifi_button_t *button = wifi_keymap_button(index);
    wifi_key_rect_t key;
    if (!button || button->kind != WIFI_BUTTON_CHAR || !wifi_keymap_button_rect(index, &key)) {
        hide_preview();
        return;
    }
    preview_text_[0] = lv_buttonmatrix_get_button_text(matrix_, index)[0];
    lv_label_set_text_static(preview_label_, preview_text_);
    const int x = (key.x1 + key.x2 - PREVIEW_W) / 2;
    lv_obj_set_pos(preview_, LV_CLAMP(PREVIEW_MIN_X, x, SCREEN - PREVIEW_MIN_X - PREVIEW_W),
                   key.y1 - PREVIEW_LIFT);
    lv_obj_remove_flag(preview_, LV_OBJ_FLAG_HIDDEN);
}

void WifiKeyboard::hide_preview()
{
    lv_obj_add_flag(preview_, LV_OBJ_FLAG_HIDDEN);
    erase(preview_text_, sizeof(preview_text_));
    lv_label_set_text_static(preview_label_, preview_text_);
}

void WifiKeyboard::arm_idle()
{
    lv_timer_reset(idle_);
    lv_timer_resume(idle_);
}

void WifiKeyboard::stop_reveal()
{
    revealing_ = false;
    lv_timer_pause(reveal_);
}

// The owner hides or closes the keyboard in its callback, which must not happen inside a matrix event.
void WifiKeyboard::schedule(lv_timer_cb_t deliver)
{
    pending_ = lv_timer_create(deliver, 0, this);
}

void WifiKeyboard::drop_pending()
{
    if (pending_) lv_timer_delete(pending_);
    pending_ = nullptr;
}

void WifiKeyboard::deliver_submit(lv_timer_t *timer)
{
    auto *self = static_cast<WifiKeyboard *>(lv_timer_get_user_data(timer));
    self->drop_pending();
    // A copy, so that the text stays intact if the callback closes or reopens the keyboard.
    wifi_password_t text = self->text_;
    self->submit_(self->context_, text.text);
    wifi_password_wipe(&text);
}

void WifiKeyboard::deliver_cancel(lv_timer_t *timer)
{
    auto *self = static_cast<WifiKeyboard *>(lv_timer_get_user_data(timer));
    self->drop_pending();
    self->cancel_(self->context_);
}

void WifiKeyboard::on_idle(lv_timer_t *timer)
{
    auto *self = static_cast<WifiKeyboard *>(lv_timer_get_user_data(timer));
    lv_timer_pause(timer);
    self->drop_pending();
    self->hide_preview();
    self->wipe_text();
    self->refresh();
    self->cancel_(self->context_);
}

void WifiKeyboard::on_reveal(lv_timer_t *timer)
{
    auto *self = static_cast<WifiKeyboard *>(lv_timer_get_user_data(timer));
    self->stop_reveal();
    self->refresh_field();
}

void WifiKeyboard::on_key(lv_event_t *e)
{
    auto *self = static_cast<WifiKeyboard *>(lv_event_get_user_data(e));
    self->press(lv_buttonmatrix_get_selected_button(self->matrix_));
}

// Runs after the matrix has updated its selection, which is cleared when the finger slides off a key.
void WifiKeyboard::on_touch(lv_event_t *e)
{
    auto *self = static_cast<WifiKeyboard *>(lv_event_get_user_data(e));
    switch (lv_event_get_code(e)) {
    case LV_EVENT_PRESSED:
    case LV_EVENT_PRESSING:
        self->show_preview(lv_buttonmatrix_get_selected_button(self->matrix_));
        break;
    case LV_EVENT_RELEASED:
    case LV_EVENT_PRESS_LOST:
        self->hide_preview();
        break;
    default: break;
    }
}

// A matrix has one font for all keys; the narrow ones need a smaller one.
void WifiKeyboard::on_key_draw(lv_event_t *e)
{
    auto *task = lv_event_get_draw_task(e);
    auto *dsc = lv_draw_task_get_label_dsc(task);
    if (!dsc) return;
    const wifi_button_t *button = wifi_keymap_button(dsc->base.id1);
    if (!button) return;
    const lv_font_t *font = key_font(button->kind);
    // The text area was sized for the matrix font: centre the smaller text in it.
    dsc->ofs_y = (lv_font_get_line_height(dsc->font) - lv_font_get_line_height(font)) / 2;
    dsc->align = LV_TEXT_ALIGN_CENTER;
    dsc->font = font;
}

void WifiKeyboard::on_eye(lv_event_t *e)
{
    auto *self = static_cast<WifiKeyboard *>(lv_event_get_user_data(e));
    self->plain_ = !self->plain_;
    self->arm_idle();
    self->refresh_field();
}

void WifiKeyboard::on_delete(lv_event_t *e)
{
    static_cast<WifiKeyboard *>(lv_event_get_user_data(e))->release();
}
}
