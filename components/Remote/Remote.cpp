#include "Remote.hpp"
#include "battery_service.hpp"
#include "esp_timer.h"
#include "ui_text.h"
#include <cstdio>
#include <new>
LV_IMAGE_DECLARE(img_app_remote);

using namespace app_ui;
namespace esp_brookesia::apps {
namespace {
// Actions above the back button's 0: the commands of the remote, then those of the screen.
constexpr int COMMAND = 1, ASK_FORGET = 100, KEEP = 101, RETRY = 102;
constexpr int command(media_remote_command_t c) { return COMMAND + c; }
void visible(lv_obj_t *o, bool yes) { if (yes) lv_obj_remove_flag(o, LV_OBJ_FLAG_HIDDEN); else lv_obj_add_flag(o, LV_OBJ_FLAG_HIDDEN); }
}

Remote *Remote::instance_;
Remote *Remote::requestInstance()
{
    if (!instance_) instance_ = new(std::nothrow) Remote;
    return instance_;
}
Remote::Remote(): App(tr(TXT_APP_REMOTE), &img_app_remote, true, false, false) {}

lv_obj_t *Remote::key(const char *symbol, int x, int y, int size, int action, const lv_font_t *font, bool primary)
{
    auto *o = button(controls_, symbol, x, y, size, size, action, event, this, primary);
    lv_obj_set_style_radius(o, LV_RADIUS_CIRCLE, 0);
    auto *name = lv_obj_get_child(o, 0);
    lv_obj_set_style_text_font(name, font, 0);
    lv_obj_center(name);
    return o;
}

bool Remote::run()
{
    root_ = screen(tr(TXT_APP_REMOTE), event, this);
    title_ = label(root_, "", 40, 88, 280, &ui_font_cjk_16);
    detail_ = label(root_, "", 50, 112, 260, &ui_font_12, MUTED);
    message_ = label(root_, "", 45, 128, 270, &ui_font_16);
    for (auto *o : {title_, detail_, message_}) lv_obj_set_style_text_align(o, LV_TEXT_ALIGN_CENTER, 0);
    for (auto *o : {title_, detail_}) lv_label_set_long_mode(o, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_height(title_, ui_font_cjk_16.line_height);
    lv_obj_set_height(detail_, ui_font_12.line_height);

    controls_ = box(root_, 0, 134, 360, 146, BG, 0);
    key(LV_SYMBOL_PREV, 50, 8, 68, command(MEDIA_REMOTE_PREVIOUS), &lv_font_montserrat_24);
    play_ = key(LV_SYMBOL_PLAY, 138, 0, 84, command(MEDIA_REMOTE_PLAY_PAUSE), &lv_font_montserrat_32, true);
    key(LV_SYMBOL_NEXT, 242, 8, 68, command(MEDIA_REMOTE_NEXT), &lv_font_montserrat_24);
    key(LV_SYMBOL_VOLUME_MID, 112, 92, 54, command(MEDIA_REMOTE_VOLUME_DOWN), &lv_font_montserrat_20);
    key(LV_SYMBOL_VOLUME_MAX, 194, 92, 54, command(MEDIA_REMOTE_VOLUME_UP), &lv_font_montserrat_20);

    // Their texts and actions depend on the page.
    left_ = button(root_, "", 0, 0, 10, 10, 0, event, this);
    right_ = button(root_, "", 0, 0, 10, 10, 0, event, this);
    page_ = Page::None;
    button_presses_ = bsp_user_button_get_press_count();
    timer_ = lv_timer_create(poll, 100, this);
    if (!timer_) { close(); return false; }
    startWorker();
    refresh();
    return true;
}

// Without its worker the page says that Bluetooth failed and offers another try.
bool Remote::startWorker()
{
    failed_ = false;
    // Pairings are written to flash, so the stack must be internal.
    const bool started = start("remote", 4096, 2, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    if (!started) failed_ = true;
    return started;
}

void Remote::work()
{
    if (media_remote_start() != ESP_OK) { failed_ = true; return; }
    while (!stopping()) vTaskDelay(pdMS_TO_TICKS(50));
    media_remote_stop();
}

void Remote::show(Page page)
{
    page_ = page;
    visible(controls_, page == Page::Controls);
    visible(title_, page == Page::Controls);
    visible(detail_, page == Page::Controls);
    visible(message_, page != Page::Controls);
}

static void place(lv_obj_t *o, const char *s, int x, int y, int w, int h, int action)
{
    visible(o, s != nullptr);
    if (!s) return;
    text(lv_obj_get_child(o, 0), s);
    lv_obj_set_width(lv_obj_get_child(o, 0), w);
    lv_obj_set_pos(o, x, y);
    lv_obj_set_size(o, w, h);
    lv_obj_center(lv_obj_get_child(o, 0));
    lv_obj_set_user_data(o, reinterpret_cast<void *>(static_cast<intptr_t>(action)));
}

void Remote::refresh()
{
    media_remote_status_t s;
    media_remote_get(&s);
    const auto battery = battery_service_snapshot();
    media_remote_set_battery(battery_has_values(battery_state(battery, esp_timer_get_time())) ? battery.data.percent : 0xff);

    if (page_ == Page::Forget && !failed_) {
        text(message_, tr(TXT_REMOTE_FORGET_ASK));
        place(left_, tr(TXT_CANCEL), 66, 230, 108, 46, KEEP);
        place(right_, tr(TXT_REMOTE_FORGET), 186, 230, 108, 46, command(MEDIA_REMOTE_FORGET));
        return;
    }
    if (failed_ || s.state == MEDIA_REMOTE_STARTING) {
        show(Page::Message);
        text(message_, tr(failed_ ? TXT_REMOTE_FAILED : TXT_REMOTE_STARTING));
        place(left_, failed_ ? tr(TXT_TRY_AGAIN) : nullptr, 90, 230, 180, 46, RETRY);
        place(right_, nullptr, 0, 0, 0, 0, 0);
        return;
    }
    if (s.state == MEDIA_REMOTE_PAIRING) {
        show(Page::Message);
        char line[200];
        snprintf(line, sizeof(line), tr(TXT_REMOTE_PAIR_HINT), MEDIA_REMOTE_NAME);
        text(message_, line);
        place(left_, s.paired ? tr(TXT_CANCEL) : nullptr, 66, 246, 108, 42, command(MEDIA_REMOTE_CANCEL));
        place(right_, s.paired ? tr(TXT_REMOTE_FORGET) : nullptr, 186, 246, 108, 42, ASK_FORGET);
        return;
    }
    const bool connected = s.state == MEDIA_REMOTE_CONNECTED;
    show(Page::Controls);
    text(title_, !connected ? tr(TXT_REMOTE_WAITING) : !s.has_track ? tr(TXT_REMOTE_CONNECTED) :
         s.track.title[0] ? s.track.title : tr(TXT_REMOTE_NOTHING));
    text(detail_, connected && s.has_track && s.track.title[0] ? s.track.artist : "");
    text(lv_obj_get_child(play_, 0), !s.has_track ? LV_SYMBOL_PLAY " " LV_SYMBOL_PAUSE : s.track.playing ? LV_SYMBOL_PAUSE : LV_SYMBOL_PLAY);
    lv_obj_set_style_text_font(lv_obj_get_child(play_, 0), s.has_track ? &lv_font_montserrat_32 : &lv_font_montserrat_20, 0);
    for (uint32_t i = 0; i < lv_obj_get_child_count(controls_); ++i) enabled(lv_obj_get_child(controls_, i), connected);
    place(left_, tr(TXT_REMOTE_PAIR), 110, 290, 140, 36, command(MEDIA_REMOTE_PAIR));
    place(right_, nullptr, 0, 0, 0, 0, 0);
}

void Remote::event(lv_event_t *e)
{
    auto *self = static_cast<Remote *>(lv_event_get_user_data(e));
    const int id = action(e);
    if (id == 0) { self->back(); return; }
    if (id == ASK_FORGET) {
        self->show(Page::Forget);
    } else if (id == KEEP) {
        self->show(Page::Message);
    } else if (id == RETRY) {
        self->stop();
        self->startWorker();
    } else {
        if (self->page_ == Page::Forget) self->show(Page::Message);
        media_remote_send(static_cast<media_remote_command_t>(id - COMMAND));
    }
    self->refresh();
}

void Remote::poll(lv_timer_t *timer)
{
    auto *self = static_cast<Remote *>(lv_timer_get_user_data(timer));
    const uint32_t presses = bsp_user_button_get_press_count();
    if (presses != self->button_presses_) {
        self->button_presses_ = presses;
        self->notifyCoreClosed();
        return;
    }
    self->refresh();
}

bool Remote::pause() { if (timer_) lv_timer_pause(timer_); stop(); return true; }
bool Remote::resume()
{
    button_presses_ = bsp_user_button_get_press_count();
    if (timer_) lv_timer_resume(timer_);
    page_ = Page::None;     // a question from before the pause has lost its context
    startWorker();
    return true;
}
bool Remote::close()
{
    stop();
    if (timer_) { lv_timer_delete(timer_); timer_ = nullptr; }
    if (root_) lv_obj_delete(root_);
    root_ = nullptr;
    return true;
}
}
