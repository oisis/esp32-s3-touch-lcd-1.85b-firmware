#include "AppGroup.hpp"

using namespace app_ui;
using Context = esp_brookesia::systems::base::Context;
namespace esp_brookesia::apps {
AppGroup::AppGroup(const char *name, const lv_image_dsc_t *icon): App(name, icon, true, false, false) {}

void AppGroup::add(systems::phone::App *app)
{
    if (app_count_ < MAX_APPS) apps_[app_count_++] = app;
}

bool AppGroup::init()
{
    phone_ = getSystem();
    // Registered after the framework's own handler, so a stopped app is already closed here.
    return phone_->registerAppEventCallback(appEvent, this);
}

bool AppGroup::deinit()
{
    phone_->unregisterAppEventCallback(appEvent, this);
    return close();
}

bool AppGroup::run()
{
    root_ = screen(getName(), event, this);
    if (app_count_ <= ROW) {
        // A single row uses the wide middle of the round screen.
        const int left = (BSP_LCD_H_RES - static_cast<int>(app_count_) * 100 + 4) / 2;
        for (unsigned i = 0; i < app_count_; ++i) createTile(apps_[i], {left + static_cast<int>(i) * 100, 126, 96, 120, 72, &ui_font_14});
    } else {
        const unsigned row = app_count_ == 4 ? 2 : ROW;
        const int left = (BSP_LCD_H_RES - static_cast<int>(row) * 90 + 6) / 2;
        for (unsigned i = 0; i < app_count_; ++i) createTile(apps_[i], {left + static_cast<int>(i % row) * 90, 88 + static_cast<int>(i / row) * 102, 84, 98, 56, &ui_font_12});
    }
    button_presses_ = bsp_user_button_get_press_count();
    timer_ = lv_timer_create(poll, 50, this);
    if (!timer_) { close(); return false; }
    return true;
}

void AppGroup::createTile(systems::phone::App *app, const Tile &size)
{
    auto *tile = box(root_, size.x, size.y, size.w, size.h);
    lv_obj_add_flag(tile, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_bg_color(tile, lv_color_hex(0xe5ecf8), LV_STATE_PRESSED);
    lv_obj_set_user_data(tile, reinterpret_cast<void *>(static_cast<intptr_t>(app->getId())));
    lv_obj_add_event_cb(tile, event, LV_EVENT_CLICKED, this);

    auto *icon = lv_image_create(tile);
    lv_image_set_src(icon, app->getLauncherIcon().resource);
    lv_obj_set_pos(icon, (size.w - size.icon) / 2, 4);
    lv_obj_set_size(icon, size.icon, size.icon);
    lv_image_set_inner_align(icon, LV_IMAGE_ALIGN_CONTAIN);

    auto *name = label(tile, app->getName(), 2, size.icon + 6, size.w - 4, size.font);
    lv_obj_set_height(name, 2 * size.font->line_height);
    lv_label_set_long_mode(name, LV_LABEL_LONG_DOT);
    lv_obj_set_style_text_align(name, LV_TEXT_ALIGN_CENTER, 0);
}

// The app starts before this returns, and the framework may close this menu to make room for it.
void AppGroup::start(int id)
{
    const Context::AppEventData data = {.id = id, .type = Context::AppEventType::START, .data = nullptr};
    phone_->sendAppEvent(&data);
}

bool AppGroup::contains(int id) const
{
    for (unsigned i = 0; i < app_count_; ++i) {
        if (apps_[i]->getId() == id) return true;
    }
    return false;
}

void AppGroup::event(lv_event_t *e)
{
    auto *self = static_cast<AppGroup *>(lv_event_get_user_data(e));
    const auto id = action(e);
    if (id == 0) self->back();
    else self->start(id);
}

// A closed app leads to the desktop; one of the menu's apps leads back to the menu.
void AppGroup::appEvent(lv_event_t *e)
{
    auto *self = static_cast<AppGroup *>(lv_event_get_user_data(e));
    const auto *data = static_cast<const Context::AppEventData *>(lv_event_get_param(e));
    if (data->type != Context::AppEventType::STOP || !self->contains(data->id)) return;
    // Closing a card in the recents screen sends the same event and must stay there.
    auto *recents = self->phone_->getDisplay().getRecentsScreen();
    if (recents && recents->checkVisible()) return;
    self->start(self->getId());
}

void AppGroup::poll(lv_timer_t *timer)
{
    auto *self = static_cast<AppGroup *>(lv_timer_get_user_data(timer));
    const uint32_t presses = bsp_user_button_get_press_count();
    if (presses == self->button_presses_) return;
    self->button_presses_ = presses;
    // An app started from the menu does not pause it; BOOT belongs to that app then.
    if (lv_screen_active() == lv_obj_get_screen(self->root_)) self->back();
}

bool AppGroup::pause() { if (timer_) lv_timer_pause(timer_); return true; }
bool AppGroup::resume()
{
    button_presses_ = bsp_user_button_get_press_count();
    if (timer_) lv_timer_resume(timer_);
    return true;
}
bool AppGroup::close()
{
    if (timer_) { lv_timer_delete(timer_); timer_ = nullptr; }
    if (root_) lv_obj_delete(root_);
    root_ = nullptr;
    return true;
}
}
