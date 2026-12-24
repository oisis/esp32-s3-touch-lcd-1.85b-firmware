#include "AppGroup.hpp"
#include <algorithm>
#include "drum_scroll.h"

using namespace app_ui;
using Context = esp_brookesia::systems::base::Context;
namespace {
constexpr int VIEW_W = 252, VIEW_Y = 82, VIEW_H = 236, ICON = 56, ROW_H = 68, PITCH = ROW_H + 8;
}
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
    auto *list = box(root_, (BSP_LCD_H_RES - VIEW_W) / 2, VIEW_Y, VIEW_W, VIEW_H, BG, 0);
    lv_obj_add_flag(list, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE); // drags between rows scroll too
    lv_obj_remove_flag(list, LV_OBJ_FLAG_GESTURE_BUBBLE | LV_OBJ_FLAG_SCROLL_CHAIN);
    lv_obj_set_scroll_dir(list, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(list, LV_SCROLLBAR_MODE_OFF);
    // Every app can turn to the middle, the first and the last one too.
    lv_obj_set_style_pad_ver(list, (VIEW_H - ROW_H) / 2, 0);
    lv_obj_set_scroll_snap_y(list, LV_SCROLL_SNAP_CENTER);
    for (unsigned i = 0; i < app_count_; ++i) createRow(list, i);
    lv_obj_update_layout(list);
    lv_obj_scroll_to_y(list, static_cast<int>(std::min(middle_, app_count_ - 1)) * PITCH, LV_ANIM_OFF);
    drum_scroll_attach(list);
    return true;
}

void AppGroup::createRow(lv_obj_t *list, unsigned index)
{
    auto *app = apps_[index];
    auto *row = box(list, 0, static_cast<int>(index) * PITCH, VIEW_W, ROW_H, PANEL, 18);
    lv_obj_add_flag(row, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_bg_color(row, lv_color_hex(PANEL_PRESSED), LV_STATE_PRESSED);
    lv_obj_set_user_data(row, reinterpret_cast<void *>(static_cast<intptr_t>(app->getId())));
    lv_obj_add_event_cb(row, event, LV_EVENT_CLICKED, this);

    auto *icon = lv_image_create(row);
    lv_image_set_src(icon, app->getLauncherIcon().resource);
    lv_obj_set_pos(icon, 8, (ROW_H - ICON) / 2);
    lv_obj_set_size(icon, ICON, ICON);
    lv_image_set_inner_align(icon, LV_IMAGE_ALIGN_CONTAIN);

    constexpr int NAME_X = 8 + ICON + 12, NAME_W = VIEW_W - NAME_X - 10;
    const auto *font = ui_font_fitting(app->getName(), NAME_W, 1);
    auto *name = label(row, app->getName(), NAME_X, (ROW_H - font->line_height) / 2, NAME_W, font);
    lv_obj_set_height(name, font->line_height);
    lv_label_set_long_mode(name, LV_LABEL_LONG_DOT);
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
    if (id == 0) {
        self->back();
        return;
    }
    // The menu opens again where it was left.
    for (unsigned i = 0; i < self->app_count_; ++i) {
        if (self->apps_[i]->getId() == id) self->middle_ = i;
    }
    self->start(id);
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

bool AppGroup::close()
{
    if (root_) lv_obj_delete(root_);
    root_ = nullptr;
    return true;
}
}
