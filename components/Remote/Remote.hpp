#pragma once
#include "systems/phone/esp_brookesia_phone_app.hpp"
#include "app_support.hpp"
#include "media_remote.h"

namespace esp_brookesia::apps {
// Controls the player of a phone or computer. Bluetooth runs only while the app is open.
class Remote final : public systems::phone::App, private AppWorker {
public:
    static Remote *requestInstance();
    ~Remote() override { close(); instance_ = nullptr; }
protected:
    bool init() override { return true; }
    bool run() override;
    bool back() override { return notifyCoreClosed(); }
    bool close() override;
    bool deinit() override { return close(); }
    bool pause() override;
    bool resume() override;
private:
    enum class Page { None, Controls, Message, Forget };
    Remote();
    void work() override;
    bool startWorker();
    void refresh();
    void show(Page page);
    lv_obj_t *key(const char *symbol, int x, int y, int size, int action, const lv_font_t *font, bool primary = false);
    static void event(lv_event_t *);
    static void poll(lv_timer_t *);
    static Remote *instance_;
    std::atomic<bool> failed_{false};
    Page page_ = Page::None;
    uint32_t button_presses_ = 0;
    lv_obj_t *root_ = nullptr, *title_ = nullptr, *detail_ = nullptr, *message_ = nullptr, *play_ = nullptr;
    lv_obj_t *controls_ = nullptr, *left_ = nullptr, *right_ = nullptr;
    lv_timer_t *timer_ = nullptr;
};
}
