// Modified from the Waveshare factory application; see NOTICE.
#pragma once
#include "systems/phone/esp_brookesia_phone_app.hpp"
#include "settings_service.h"
#include "ui_text.h"
#include "wallpaper.hpp"
#include "TailscaleSetup.hpp"
#include "WifiSetup.hpp"

namespace esp_brookesia::apps {
class Settings : public systems::phone::App {
public:
    static Settings *requestInstance(bool use_status_bar = false, bool use_navigation_bar = false);
    ~Settings() override;
    // It takes a phone and more than a few seconds to scan the code.
    bool loginCodeShown() const { return page_ == TAILSCALE && tailscale_.login_code_shown(); }
protected:
    Settings(bool status_bar, bool navigation_bar);
    bool init() override;
    bool run() override;
    bool back() override;
    bool close() override;
    bool deinit() override;
    bool pause() override;
    bool resume() override;
private:
    enum Page { HOME, WIFI, SD, FORMAT, ABOUT, LANGUAGE, ZONE, WALLPAPER, TAILSCALE, BRIGHTNESS_LEVEL, VOLUME_LEVEL, THEME };
    static Settings *instance_;
    static void event(lv_event_t *event);
    static void poll(lv_timer_t *timer);
    void show(Page page);
    void show_home();
    void show_level(int index);
    void show_format();
    void show_language();
    void show_theme();
    void show_zone();
    void show_wallpaper();
    void free_previews();
    void refresh();
    void refresh_page();
    void refresh_levels(const settings_snapshot_t &snapshot);
    void refresh_wallpaper();
    void commit_controls();
    void choose_language(ui_lang_t lang);
    void choose_theme(bool dark);
    void save_zone();
    void choose_wallpaper(uint8_t id);
    Page page_ = HOME;
    lv_obj_t *root_ = nullptr, *body_ = nullptr, *title_ = nullptr, *scroll_hint_ = nullptr;
    lv_obj_t *sliders_[2] = {}, *percent_[2] = {}, *notes_[2] = {};
    lv_obj_t *values_[6] = {};
    lv_obj_t *roller_ = nullptr;
    lv_obj_t *disk_button_ = nullptr, *format_button_ = nullptr;
    lv_obj_t *wallpapers_[WALLPAPER_BUILT_IN + 1] = {}; // the generated pictures, then the own photo
    lv_image_dsc_t previews_[WALLPAPER_BUILT_IN] = {};
    bool wall_hint_ = false;
    int32_t home_scroll_ = 0; // of the list, kept while a sub-page is open
    lv_timer_t *timer_ = nullptr;
    bool dirty_[2] = {};
    int current_[2] = {};
    WifiSetup wifi_;
    TailscaleSetup tailscale_;
};
}
