// Modified from the Waveshare factory application; see NOTICE.
#pragma once
#include "WifiKeyboard.hpp"
#include "weather_service.h"
#include "systems/phone/esp_brookesia_phone_app.hpp"
namespace esp_brookesia::apps {
class Weather : public systems::phone::App {
public:
    static Weather *requestInstance();
    ~Weather() override;
protected:
    bool init() override;
    bool run() override;
    bool back() override;
    bool close() override;
    bool deinit() override { return close(); }
    bool pause() override;
    bool resume() override;
private:
    enum View { WEATHER, KEYBOARD, RESULTS };
    Weather();
    static Weather *instance_;
    static void event(lv_event_t *);
    static void pick(lv_event_t *);
    static void poll(lv_timer_t *);
    static void submit_city(void *context,const char *text);
    static void cancel_keyboard(void *context);
    void create_city_button();
    void refresh();
    void choose_city();
    void show_results();
    void refresh_results();
    void add_place(int index);
    void close_results();
    void leave_city_choice();
    lv_obj_t *root_=nullptr,*city_=nullptr,*date_=nullptr,*temp_=nullptr,*condition_=nullptr,*humidity_=nullptr,*wind_=nullptr,*message_=nullptr;
    lv_timer_t *timer_=nullptr;
    lv_obj_t *icon_=nullptr,*direction_=nullptr,*status_=nullptr,*status_dot_=nullptr,*refresh_button_=nullptr;
    int icon_condition_=-1;
    uint32_t status_color_=0;
    bool service_ready_=false;
    lv_obj_t *city_button_=nullptr;
    lv_obj_t *results_=nullptr,*list_=nullptr,*note_=nullptr;
    WifiKeyboard keyboard_;
    View view_=WEATHER;
    weather_search_t found_={};
    bool results_shown_=false; // the answer of the search is on the screen
};
}
