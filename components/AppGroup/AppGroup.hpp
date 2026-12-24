#pragma once
#include "systems/phone/esp_brookesia_phone.hpp"
#include "app_support.hpp"

namespace esp_brookesia::apps {
// Menu of apps that belong together. They stay installed, but only the menu has a desktop icon.
class AppGroup final : public systems::phone::App {
public:
    // Both arguments must outlive the group.
    AppGroup(const char *name, const lv_image_dsc_t *icon);
    ~AppGroup() override { close(); }
    // Takes an installed app; the list follows the order of the calls.
    void add(systems::phone::App *app);
protected:
    bool init() override;
    bool run() override;
    bool back() override { return notifyCoreClosed(); }
    bool close() override;
    bool deinit() override;
private:
    static constexpr unsigned MAX_APPS = 6;
    void createRow(lv_obj_t *list, unsigned index);
    void start(int id);
    bool contains(int id) const;
    static void event(lv_event_t *);
    static void appEvent(lv_event_t *);
    systems::phone::Phone *phone_ = nullptr;
    systems::phone::App *apps_[MAX_APPS] = {};
    unsigned app_count_ = 0;
    unsigned middle_ = 1; // the first time with a neighbour on both sides
    lv_obj_t *root_ = nullptr;
};
}
