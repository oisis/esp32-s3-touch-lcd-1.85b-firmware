// Modified from the Waveshare factory application; see NOTICE.
// Round-screen Settings: the home page is one vertical list of entries.
#include "Settings.hpp"
#include "settings_service.h"
#include "settings_widgets.hpp"
#include "drum_scroll.h"
#include "usb_disk.h"
#include "esp_heap_caps.h"
#include "regions.h"
#include "src/misc/cache/instance/lv_image_cache.h"
#include <cstdio>
#include <cstring>
#include <new>
#include <string>

LV_IMAGE_DECLARE(img_app_settings);

using namespace settings_ui;

namespace {
enum Action : int { BACK = 1, OPEN_WIFI, OPEN_LANGUAGE, OPEN_SD, OPEN_ABOUT, CHECK_SD, BRIGHTNESS, VOLUME,
                    OPEN_ZONE, SAVE_ZONE, OPEN_WALLPAPER, OPEN_TAILSCALE, START_DISK, OPEN_FORMAT, FORMAT_SD,
                    OPEN_BRIGHTNESS, OPEN_VOLUME, OPEN_THEME, CHOOSE_LIGHT, CHOOSE_DARK,
                    CHOOSE_WALLPAPER, /* plus a wallpaper id */
                    CHOOSE_LANGUAGE = CHOOSE_WALLPAPER + WALLPAPER_BUILT_IN + 1 /* plus a ui_lang_t: keep it last */ };

constexpr int PREVIEW_SIZE = 72;

// Note of the pages whose choice restarts the board.
const char *restart_note(const settings_snapshot_t &snapshot)
{
    return tr(snapshot.save_error != ESP_OK ? TXT_SET_SAVE_FAILED
              : snapshot.restart_pending ? TXT_SET_RESTARTING : TXT_SET_LANG_NOTE);
}

// One line of an entry of the home list, cut with dots: LVGL needs a fixed height for that.
void row_name(lv_obj_t *row, const char *name, int width)
{
    auto *obj = label(row, name, 52, 15, width, &ui_font_20);
    lv_obj_set_height(obj, lv_font_get_line_height(&ui_font_20));
    lv_label_set_long_mode(obj, LV_LABEL_LONG_DOT);
}
}

namespace esp_brookesia::apps {
Settings *Settings::instance_;
Settings *Settings::requestInstance(bool status, bool navigation)
{
    if (!instance_) instance_ = new (std::nothrow) Settings(status, navigation);
    return instance_;
}
Settings::Settings(bool status, bool navigation) : App(tr(TXT_APP_SETTINGS), &img_app_settings, true, status, navigation) {}
Settings::~Settings() { instance_ = nullptr; }
bool Settings::init() { return settings_service_start(); }

bool Settings::run()
{
    const auto area = getVisualArea();
    root_ = box(lv_screen_active(), area.x1, area.y1, BSP_LCD_H_RES, BSP_LCD_V_RES);
    lv_obj_set_style_radius(root_, 0, 0);
    lv_obj_set_style_bg_color(root_, lv_color_hex(BACKGROUND), 0);
    button(root_, LV_SYMBOL_LEFT, 76, 40, 36, 36, BACK, event, this);
    title_ = label(root_, tr(TXT_APP_SETTINGS), 118, 46, 166, &ui_font_20);
    body_ = box(root_, (BSP_LCD_H_RES-CONTENT_W)/2, 88, CONTENT_W, 210);
    lv_obj_set_style_bg_opa(body_, LV_OPA_TRANSP, 0);
    lv_obj_add_flag(body_, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    lv_obj_remove_flag(body_, LV_OBJ_FLAG_GESTURE_BUBBLE | LV_OBJ_FLAG_SCROLL_CHAIN);
    lv_obj_set_scrollbar_mode(body_, LV_SCROLLBAR_MODE_ACTIVE);
    lv_obj_set_scroll_dir(body_, LV_DIR_VER);
    lv_obj_set_style_pad_bottom(body_, 12, 0);
    drum_scroll_attach(body_);
    scroll_hint_ = label(root_, tr(TXT_SET_SCROLL), 92, 314, 176, &ui_font_14, MUTED);
    lv_obj_set_style_text_align(scroll_hint_, LV_TEXT_ALIGN_CENTER, 0);
    home_scroll_ = 0;
    show(HOME);
    timer_ = lv_timer_create(poll, 150, this);
    if (!timer_) { close(); return false; }
    return true;
}

void Settings::commit_controls()
{
    if (dirty_[0]) settings_service_set_brightness(current_[0], true);
    if (dirty_[1]) settings_service_set_volume(current_[1], true);
    dirty_[0] = dirty_[1] = false;
}

void Settings::show(Page page)
{
    commit_controls();
    if (page_ == WIFI) wifi_.close();
    if (page_ == TAILSCALE) tailscale_.close();
    if (page_ == HOME) home_scroll_ = lv_obj_get_scroll_y(body_);
    lv_obj_clean(body_);
    free_previews();
    lv_obj_scroll_to_y(body_, 0, LV_ANIM_OFF);
    page_ = page;
    const bool scrolls = page == HOME || page == SD || page == ABOUT || page == TAILSCALE;
    if (scrolls) lv_obj_remove_flag(scroll_hint_, LV_OBJ_FLAG_HIDDEN);
    else lv_obj_add_flag(scroll_hint_, LV_OBJ_FLAG_HIDDEN);
    lv_obj_set_style_pad_bottom(body_, scrolls || page == WIFI ? 12 : 0, 0);
    std::memset(sliders_, 0, sizeof(sliders_));
    std::memset(percent_, 0, sizeof(percent_));
    std::memset(notes_, 0, sizeof(notes_));
    std::memset(values_, 0, sizeof(values_));
    std::memset(wallpapers_, 0, sizeof(wallpapers_));
    roller_ = disk_button_ = format_button_ = nullptr;
    wall_hint_ = false;
    if (page == HOME) {
        show_home();
    } else if (page == BRIGHTNESS_LEVEL || page == VOLUME_LEVEL) {
        show_level(page == VOLUME_LEVEL ? 1 : 0);
    } else if (page == WIFI) {
        wifi_.open(root_, body_, title_);
    } else if (page == TAILSCALE) {
        set_text(title_, "Tailscale");
        tailscale_.open(body_);
    } else if (page == FORMAT) {
        show_format();
    } else if (page == LANGUAGE) {
        show_language();
    } else if (page == THEME) {
        show_theme();
    } else if (page == ZONE) {
        show_zone();
    } else if (page == WALLPAPER) {
        show_wallpaper();
    } else if (page == SD) {
        set_text(title_, tr(TXT_SET_SD));
        auto *top = box(body_, 0, 0, CONTENT_W, 90);
        label(top, LV_SYMBOL_SD_CARD, 18, 20, 40, &lv_font_montserrat_32, ACCENT);
        values_[0] = label(top, "", 72, 20, 164, &ui_font_20);
        values_[1] = label(top, "", 72, 48, 168, &ui_font_14, MUTED);
        const char *names[] = {tr(TXT_SD_CAPACITY), tr(TXT_SD_FILESYSTEM), tr(TXT_SD_FREE)};
        // One font for the three names: the largest that shows each of them whole.
        const lv_font_t *font = &ui_font_20;
        for (const char *name : names) {
            const lv_font_t *fitting = ui_font_fitting(name, 120, 1);
            if (lv_font_get_line_height(fitting) < lv_font_get_line_height(font)) font = fitting;
        }
        for (int i = 0; i < 3; ++i) {
            auto *row = box(body_, 0, 106 + i * 64, CONTENT_W, 54);
            label(row, names[i], 14, (54 - lv_font_get_line_height(font)) / 2, 120, font, MUTED);
            values_[i + 2] = label(row, "--", 134, 16, 102, &ui_font_18);
            lv_obj_set_style_text_align(values_[i + 2], LV_TEXT_ALIGN_RIGHT, 0);
        }
        label(body_, tr(TXT_SD_GB_NOTE), 8, 298, 232, &ui_font_14, MUTED);
        button(body_, tr(TXT_SD_REFRESH), 0, 352, CONTENT_W, 44, CHECK_SD, event, this, true);
        disk_button_ = button(body_, tr(TXT_DISK_START), 0, 404, CONTENT_W, 44, START_DISK, event, this);
        format_button_ = button(body_, tr(TXT_SD_FORMAT), 0, 456, CONTENT_W, 44, OPEN_FORMAT, event, this);
        lv_obj_set_style_text_color(lv_obj_get_child(format_button_, 0), lv_color_hex(DANGER), 0);
    } else {
        set_text(title_, tr(TXT_SET_ABOUT));
        label(body_, "ESP32-S3\nTouch LCD 1.85B", 8, 4, 232, &ui_font_24);
        settings_snapshot_t snapshot;
        settings_service_snapshot(&snapshot);
        char flash[24], psram[24];
        std::snprintf(flash, sizeof(flash), "%lu MB", (unsigned long)snapshot.flash_mb);
        std::snprintf(psram, sizeof(psram), "%lu MB", (unsigned long)snapshot.psram_mb);
        const char *names[] = {tr(TXT_ABOUT_FIRMWARE), "ESP-IDF", tr(TXT_ABOUT_DISPLAY), "Flash", "PSRAM", "MAC"};
        const char *texts[] = {snapshot.firmware, snapshot.sdk, "360 x 360", flash, psram, snapshot.mac};
        for (int i = 0; i < 6; ++i) value_row(body_, names[i], texts[i], 84 + i * 54);
    }
    lv_obj_update_layout(body_);
    lv_obj_scroll_to_y(body_, page == HOME ? home_scroll_ : 0, LV_ANIM_OFF);
    refresh();
}

void Settings::show_home()
{
    set_text(title_, tr(TXT_APP_SETTINGS));
    // Brightness and Volume come first: their index is the one of percent_.
    const struct { const char *icon; uint32_t color; const char *name; Action action; } entries[] = {
        {LV_SYMBOL_EYE_OPEN, 0xf08c1a, tr(TXT_SET_BRIGHTNESS), OPEN_BRIGHTNESS},
        {LV_SYMBOL_VOLUME_MAX, 0xe0457b, tr(TXT_SET_VOLUME), OPEN_VOLUME},
        {LV_SYMBOL_WIFI, 0x2f7bf6, "Wi-Fi", OPEN_WIFI},
        {LV_SYMBOL_KEYBOARD, 0x23a35f, tr(TXT_SET_LANGUAGE), OPEN_LANGUAGE},
        {LV_SYMBOL_IMAGE, 0x8b5cf6, tr(TXT_SET_WALLPAPER), OPEN_WALLPAPER},
        {LV_SYMBOL_TINT, 0x4050c8, tr(TXT_SET_THEME), OPEN_THEME},
        {LV_SYMBOL_SD_CARD, 0x0d98a8, tr(TXT_SET_SD), OPEN_SD},
        {LV_SYMBOL_SHUFFLE, 0x5c6b82, "Tailscale", OPEN_TAILSCALE},
        {LV_SYMBOL_LIST, 0xd9533c, tr(TXT_SET_DEVICE), OPEN_ABOUT},
    };
    int index = 0;
    for (const auto &entry : entries) {
        auto *row = button(body_, nullptr, 0, index * 58, CONTENT_W, 52, entry.action, event, this);
        auto *badge = box(row, 10, 9, 34, 34);
        lv_obj_set_style_bg_color(badge, lv_color_hex(entry.color), 0);
        lv_obj_set_style_radius(badge, 10, 0);
        auto *icon = label(badge, entry.icon, 0, 0, 34, &ui_font_18, 0xffffff);
        lv_obj_set_style_text_align(icon, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_center(icon);
        const bool has_value = index < 2;
        row_name(row, entry.name, has_value ? 120 : 170);
        if (has_value) {
            percent_[index] = label(row, "", 170, 17, 50, &ui_font_16, MUTED);
            lv_obj_set_style_text_align(percent_[index], LV_TEXT_ALIGN_RIGHT, 0);
        }
        label(row, LV_SYMBOL_RIGHT, 226, 17, 16, &ui_font_16, MUTED);
        ++index;
    }
}

// The page of one level: 0 is the brightness, 1 the volume. Everything fits, so nothing scrolls.
void Settings::show_level(int index)
{
    set_text(title_, tr(index == 0 ? TXT_SET_BRIGHTNESS : TXT_SET_VOLUME));
    percent_[index] = label(body_, "", 0, 30, CONTENT_W, &lv_font_montserrat_32);
    lv_obj_set_style_text_align(percent_[index], LV_TEXT_ALIGN_CENTER, 0);
    auto *slider = sliders_[index] = lv_slider_create(body_);
    lv_obj_set_pos(slider, 22, 98); lv_obj_set_size(slider, 204, 14);
    lv_slider_set_range(slider, index == 0 ? 10 : 0, 100);
    lv_obj_set_style_bg_color(slider, lv_color_hex(TRACK), LV_PART_MAIN);
    lv_obj_set_style_bg_color(slider, lv_color_hex(ACCENT), LV_PART_INDICATOR);
    lv_obj_set_style_bg_color(slider, lv_color_hex(ACCENT), LV_PART_KNOB);
    lv_obj_set_style_pad_all(slider, 11, LV_PART_KNOB);
    lv_obj_set_ext_click_area(slider, 22);
    lv_obj_remove_flag(slider, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_set_user_data(slider, reinterpret_cast<void *>(index == 0 ? BRIGHTNESS : VOLUME));
    lv_obj_add_event_cb(slider, event, LV_EVENT_ALL, this);
    if (index == 1) enabled(slider, bsp_get_init_status()->audio == ESP_OK);
    notes_[index] = label(body_, "", 0, 150, CONTENT_W, &ui_font_16, MUTED);
    lv_obj_set_style_text_align(notes_[index], LV_TEXT_ALIGN_CENTER, 0);
}

void Settings::show_format()
{
    set_text(title_, tr(TXT_SET_SD));
    auto *warning = label(body_, tr(TXT_SD_FORMAT_WARN), 0, 8, CONTENT_W, ui_font_fitting(tr(TXT_SD_FORMAT_WARN), CONTENT_W, 4));
    lv_obj_set_style_text_align(warning, LV_TEXT_ALIGN_CENTER, 0);
    auto *format = button(body_, tr(TXT_SD_FORMAT_GO), 0, 108, CONTENT_W, 44, FORMAT_SD, event, this, true);
    lv_obj_set_style_bg_color(format, lv_color_hex(DANGER), 0);
    lv_obj_set_style_bg_color(format, lv_color_hex(DANGER_PRESSED), LV_STATE_PRESSED);
    // Cancel is where the button of the previous page was, so a double tap deletes nothing.
    button(body_, tr(TXT_CANCEL), 0, 160, CONTENT_W, 44, OPEN_SD, event, this);
}

void Settings::show_language()
{
    set_text(title_, tr(TXT_SET_LANGUAGE));
    /* Each language is named in itself. */
    const struct { ui_lang_t lang; const char *name; } languages[] = {
        {UI_LANG_DE, "Deutsch"}, {UI_LANG_EN, "English"}, {UI_LANG_ES, "Español"},
        {UI_LANG_FR, "Français"}, {UI_LANG_PL, "Polski"}, {UI_LANG_PT, "Português"},
    };
    static_assert(sizeof(languages) / sizeof(languages[0]) == UI_LANG_COUNT);
    for (int i = 0; i < UI_LANG_COUNT; ++i) {
        const bool active = languages[i].lang == ui_lang();
        char caption[24];
        std::snprintf(caption, sizeof(caption), "%s%s", active ? LV_SYMBOL_OK " " : "", languages[i].name);
        auto *choice = button(body_, caption, i % 2 ? 128 : 0, i / 2 * 46, 120, 40,
                              CHOOSE_LANGUAGE + static_cast<int>(languages[i].lang), event, this);
        if (active) {
            lv_obj_set_style_border_width(choice, 2, 0);
            lv_obj_set_style_border_color(choice, lv_color_hex(ACCENT), 0);
        }
    }
    notes_[0] = label(body_, "", 0, 138, CONTENT_W, &ui_font_14, MUTED);
    lv_obj_set_style_text_align(notes_[0], LV_TEXT_ALIGN_CENTER, 0);
    char zone[64];
    std::snprintf(zone, sizeof(zone), tr(TXT_SET_ZONE_VALUE), region_current()->city);
    button(body_, zone, 0, 160, CONTENT_W, 44, OPEN_ZONE, event, this);
}

void Settings::show_theme()
{
    set_text(title_, tr(TXT_SET_THEME));
    const ui_text_id_t names[] = {TXT_THEME_LIGHT, TXT_THEME_DARK};
    for (int i = 0; i < 2; ++i) {
        const bool active = ui_theme_dark() == (i == 1);
        char caption[32];
        std::snprintf(caption, sizeof(caption), "%s%s", active ? LV_SYMBOL_OK " " : "", tr(names[i]));
        auto *choice = button(body_, caption, 0, 14 + i * 64, CONTENT_W, 54, CHOOSE_LIGHT + i, event, this);
        if (active) {
            lv_obj_set_style_border_width(choice, 2, 0);
            lv_obj_set_style_border_color(choice, lv_color_hex(ACCENT), 0);
        }
    }
    notes_[0] = label(body_, "", 0, 148, CONTENT_W, &ui_font_16, MUTED);
    lv_obj_set_style_text_align(notes_[0], LV_TEXT_ALIGN_CENTER, 0);
}

void Settings::show_zone()
{
    set_text(title_, tr(TXT_SET_ZONE));
    std::string cities;
    uint32_t current = 0;
    for (size_t i = 0; i < region_count(); ++i) {
        if (i) cities += '\n';
        cities += region_at(i)->city;
        if (region_at(i) == region_current()) current = i;
    }
    roller_ = lv_roller_create(body_);
    lv_roller_set_options(roller_, cities.c_str(), LV_ROLLER_MODE_NORMAL);
    lv_obj_set_pos(roller_, 0, 0);
    lv_obj_set_size(roller_, CONTENT_W, 132);
    lv_obj_set_style_radius(roller_, 14, 0);
    lv_obj_set_style_border_width(roller_, 0, 0);
    lv_obj_set_style_bg_color(roller_, lv_color_hex(PANEL), 0);
    lv_obj_set_style_text_font(roller_, &ui_font_20, 0);
    lv_obj_set_style_text_color(roller_, lv_color_hex(MUTED), 0);
    // Three whole rows fit: the chosen city and one neighbour on each side.
    lv_obj_set_style_text_line_space(roller_, 22, 0);
    lv_obj_set_style_text_font(roller_, &ui_font_24, LV_PART_SELECTED);
    lv_obj_set_style_text_color(roller_, lv_color_white(), LV_PART_SELECTED);
    lv_obj_set_style_bg_color(roller_, lv_color_hex(ACCENT), LV_PART_SELECTED);
    // A drag on the list must not move the page or reach the desktop gestures.
    lv_obj_remove_flag(roller_, static_cast<lv_obj_flag_t>(LV_OBJ_FLAG_GESTURE_BUBBLE | LV_OBJ_FLAG_SCROLL_CHAIN));
    lv_roller_set_selected(roller_, current, LV_ANIM_OFF);
    notes_[0] = label(body_, "", 0, 139, CONTENT_W, &ui_font_14, MUTED);
    lv_obj_set_style_text_align(notes_[0], LV_TEXT_ALIGN_CENTER, 0);
    button(body_, tr(TXT_SET_SAVE), 0, 162, CONTENT_W, 44, SAVE_ZONE, event, this, true);
}

void Settings::show_wallpaper()
{
    set_text(title_, tr(TXT_SET_WALLPAPER));
    for (int i = 0; i <= WALLPAPER_BUILT_IN; ++i) {
        auto *tile = button(body_, nullptr, i % 3 * (PREVIEW_SIZE + 16), i / 3 * (PREVIEW_SIZE + 10),
                            PREVIEW_SIZE, PREVIEW_SIZE, CHOOSE_WALLPAPER + i, event, this);
        wallpapers_[i] = tile;
        // The border of the selected tile is drawn over its picture.
        lv_obj_set_style_border_width(tile, 4, LV_STATE_CHECKED);
        lv_obj_set_style_border_color(tile, lv_color_hex(ACCENT), LV_STATE_CHECKED);
        lv_obj_set_style_border_post(tile, true, 0);
        if (i == WALLPAPER_PHOTO) {
            auto *icon = label(tile, LV_SYMBOL_IMAGE, 0, 0, PREVIEW_SIZE, &lv_font_montserrat_32, ACCENT);
            lv_obj_set_style_text_align(icon, LV_TEXT_ALIGN_CENTER, 0);
            lv_obj_center(icon);
            continue;
        }
        const size_t bytes = PREVIEW_SIZE * PREVIEW_SIZE * sizeof(uint16_t);
        auto *pixels = static_cast<uint16_t *>(heap_caps_malloc(bytes, MALLOC_CAP_SPIRAM));
        if (!pixels) continue;
        wallpaper_preview(i, pixels, PREVIEW_SIZE);
        lv_image_dsc_t &preview = previews_[i];
        preview.header.magic = LV_IMAGE_HEADER_MAGIC;
        preview.header.cf = LV_COLOR_FORMAT_RGB565;
        preview.header.w = preview.header.h = PREVIEW_SIZE;
        preview.header.stride = PREVIEW_SIZE * sizeof(uint16_t);
        preview.data_size = bytes;
        preview.data = reinterpret_cast<const uint8_t *>(pixels);
        // A background picture follows the rounded corners and does not move with the border.
        lv_obj_set_style_bg_image_src(tile, &preview, 0);
    }
    notes_[0] = label(body_, "", 0, 160, CONTENT_W, &ui_font_16, MUTED);
    lv_obj_set_style_text_align(notes_[0], LV_TEXT_ALIGN_CENTER, 0);
}

// Call only after the objects that show the previews are deleted.
void Settings::free_previews()
{
    for (auto &preview : previews_) {
        if (!preview.data) continue;
        lv_image_cache_drop(&preview);
        heap_caps_free(const_cast<uint8_t *>(preview.data));
        preview = {};
    }
}

void Settings::refresh_wallpaper()
{
    const wallpaper_state_t state = wallpaper_state();
    for (int i = 0; i <= WALLPAPER_BUILT_IN; ++i) {
        if (i == state.selected) lv_obj_add_state(wallpapers_[i], LV_STATE_CHECKED);
        else lv_obj_remove_state(wallpapers_[i], LV_STATE_CHECKED);
    }
    const char *note = state.selected == WALLPAPER_PHOTO ? tr(TXT_WALL_PHOTO) : "";
    if (state.error != ESP_OK) note = tr(TXT_SET_APPLY_FAILED);
    if (wall_hint_) note = tr(TXT_WALL_HINT);
    if (state.busy) note = tr(TXT_SET_APPLYING);
    set_text(notes_[0], note);
}

// The values of the home list, or the page of one level: only what is on the screen is set.
void Settings::refresh_levels(const settings_snapshot_t &snapshot)
{
    for (int i = 0; i < 2; ++i) {
        if (!percent_[i]) continue;
        if (!dirty_[i] && !(sliders_[i] && lv_slider_is_dragged(sliders_[i]))) {
            current_[i] = i == 0 ? snapshot.brightness : snapshot.volume;
            if (sliders_[i]) lv_slider_set_value(sliders_[i], current_[i], LV_ANIM_OFF);
        }
        char text[16];
        std::snprintf(text, sizeof(text), "%d%%", current_[i]);
        set_text(percent_[i], text);
        if (!notes_[i]) continue;
        const char *note = snapshot.controls_pending ? tr(TXT_SET_APPLYING) : "";
        if (snapshot.controls_error != ESP_OK) note = tr(TXT_SET_APPLY_FAILED);
        if (snapshot.save_error != ESP_OK) note = tr(TXT_SET_SAVE_FAILED);
        if (i == 1 && bsp_get_init_status()->audio != ESP_OK) note = tr(TXT_SET_NO_AUDIO);
        set_text(notes_[i], note);
    }
}

void Settings::refresh()
{
    if (!body_) return;
    refresh_page();
    drum_scroll_update(body_);
}

void Settings::refresh_page()
{
    if (page_ == WIFI) { wifi_.refresh(); return; }
    if (page_ == TAILSCALE) {
        tailscale_.refresh();
        // Its length depends on the state.
        const bool scrolls = lv_obj_get_scroll_top(body_) > 0 || lv_obj_get_scroll_bottom(body_) > 0;
        lv_obj_set_flag(scroll_hint_, LV_OBJ_FLAG_HIDDEN, !scrolls);
        return;
    }
    if (page_ == WALLPAPER) { refresh_wallpaper(); return; }
    settings_snapshot_t snapshot;
    settings_service_snapshot(&snapshot);
    char text[96];
    if (page_ == HOME || page_ == BRIGHTNESS_LEVEL || page_ == VOLUME_LEVEL) {
        refresh_levels(snapshot);
    } else if (page_ == SD) {
        set_text(values_[0], tr(snapshot.sd_formatting ? TXT_SD_FORMATTING
                                : snapshot.sd_busy ? TXT_SD_CHECKING
                                : snapshot.sd_format_failed ? TXT_SD_FORMAT_FAILED
                                : snapshot.sd.mounted ? TXT_SD_MOUNTED : TXT_SD_UNAVAILABLE));
        set_text(values_[1], snapshot.sd_formatting ? tr(TXT_SD_KEEP_ON) : snapshot.sd_busy ? tr(TXT_SD_WAIT)
                             : snapshot.sd_error == ESP_OK ? "/sdcard" : esp_err_to_name(snapshot.sd_error));
        const uint64_t bytes[] = {snapshot.sd.capacity_bytes, snapshot.sd.total_bytes, snapshot.sd.free_bytes};
        for (int i = 0; i < 3; ++i) {
            if (snapshot.sd.mounted) std::snprintf(text, sizeof(text), "%.2f GB", bytes[i] / 1e9);
            else std::snprintf(text, sizeof(text), "--");
            set_text(values_[i + 2], ui_decimal(text));
        }
        enabled(disk_button_, snapshot.sd.mounted && !snapshot.sd_busy);
        enabled(format_button_, !snapshot.sd_busy);
    } else if (page_ == LANGUAGE || page_ == ZONE || page_ == THEME) {
        set_text(notes_[0], restart_note(snapshot));
    }
}

void Settings::choose_language(ui_lang_t lang)
{
    if (lang == ui_lang()) return;
    settings_service_set_language(lang);
    refresh();
}

void Settings::choose_theme(bool dark)
{
    if (dark == ui_theme_dark()) return;
    settings_service_set_dark_theme(dark);
    refresh();
}

void Settings::save_zone()
{
    const region_t *region = region_at(lv_roller_get_selected(roller_));
    if (region == region_current()) { show(LANGUAGE); return; }
    settings_service_set_region(region->id);
    refresh();
}

void Settings::choose_wallpaper(uint8_t id)
{
    wall_hint_ = id == WALLPAPER_PHOTO && !wallpaper_state().has_photo;
    if (!wall_hint_) wallpaper_choose(id);
    refresh();
}

void Settings::event(lv_event_t *e)
{
    auto *app = static_cast<Settings *>(lv_event_get_user_data(e));
    auto *target = static_cast<lv_obj_t *>(lv_event_get_target(e));
    Action action = static_cast<Action>(reinterpret_cast<intptr_t>(lv_obj_get_user_data(target)));
    auto code = lv_event_get_code(e);
    if (action == BRIGHTNESS || action == VOLUME) {
        const int index = action == BRIGHTNESS ? 0 : 1;
        if (code == LV_EVENT_VALUE_CHANGED) {
            app->current_[index] = lv_slider_get_value(target);
            app->dirty_[index] = true;
            if (index == 0) settings_service_set_brightness(app->current_[index], false);
            else settings_service_set_volume(app->current_[index], false);
            app->refresh();
        } else if (code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST || code == LV_EVENT_DEFOCUSED) app->commit_controls();
        return;
    }
    if (code != LV_EVENT_CLICKED) return;
    if (action >= CHOOSE_LANGUAGE) {
        app->choose_language(static_cast<ui_lang_t>(action - CHOOSE_LANGUAGE));
        return;
    }
    if (action >= CHOOSE_WALLPAPER) {
        app->choose_wallpaper(action - CHOOSE_WALLPAPER);
        return;
    }
    switch (action) {
    case BACK: app->back(); break;
    case OPEN_BRIGHTNESS: app->show(BRIGHTNESS_LEVEL); break;
    case OPEN_VOLUME: app->show(VOLUME_LEVEL); break;
    case OPEN_WIFI: app->show(WIFI); break;
    case OPEN_THEME: app->show(THEME); break;
    case CHOOSE_LIGHT: app->choose_theme(false); break;
    case CHOOSE_DARK: app->choose_theme(true); break;
    case OPEN_LANGUAGE: app->show(LANGUAGE); break;
    case OPEN_SD: settings_service_check_sd(); app->show(SD); break;
    case OPEN_ABOUT: app->show(ABOUT); break;
    case OPEN_ZONE: app->show(ZONE); break;
    case SAVE_ZONE: app->save_zone(); break;
    case OPEN_WALLPAPER: app->show(WALLPAPER); break;
    case OPEN_TAILSCALE: app->show(TAILSCALE); break;
    case CHECK_SD: settings_service_check_sd(); app->refresh(); break;
    case START_DISK: usb_disk_enter(); break;
    case OPEN_FORMAT: app->show(FORMAT); break;
    case FORMAT_SD: settings_service_format_sd(); app->show(SD); break;
    default: break;
    }
}
void Settings::poll(lv_timer_t *timer) { static_cast<Settings *>(lv_timer_get_user_data(timer))->refresh(); }
bool Settings::back()
{
    if (page_ == WIFI && wifi_.back()) return true;
    if (page_ == TAILSCALE && tailscale_.back()) return true;
    if (page_ == ZONE) { show(LANGUAGE); return true; }
    if (page_ == FORMAT) { show(SD); return true; }
    if (page_ != HOME) { show(HOME); return true; }
    return notifyCoreClosed();
}
bool Settings::close()
{
    commit_controls();
    if (timer_) { lv_timer_delete(timer_); timer_ = nullptr; }
    wifi_.close();
    tailscale_.close();
    if (root_) lv_obj_delete(root_);
    free_previews();
    root_ = body_ = title_ = scroll_hint_ = roller_ = disk_button_ = format_button_ = nullptr;
    return true;
}
bool Settings::deinit() { return close(); }
bool Settings::pause()
{
    commit_controls();
    wifi_.suspend();
    if (timer_) lv_timer_pause(timer_);
    return true;
}
bool Settings::resume() { if (timer_) lv_timer_resume(timer_); refresh(); return true; }
}
