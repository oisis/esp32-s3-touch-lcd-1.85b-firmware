// Modified from the Waveshare factory application; see NOTICE.
#include "Weather.hpp"
#include "app_support.hpp"
#include "ui_text.h"
#include "drum_scroll.h"
#include "assets/weather_icons.h"
#include <cstdio>
#include <cstring>
#include <new>
LV_IMAGE_DECLARE(img_app_weather);
using namespace app_ui;
namespace {
constexpr ThemeColor PAPER{0xf6faf8, 0x101b17}, CARD{0xffffff, 0x1c2b25}, TEXT{0x20362e, 0xe6f1ec}, SECONDARY{0x6a7e74, 0x95aaa0};
constexpr ThemeColor ACCENT{0x16765b, 0x4cc39c}, RULE{0xe0eae4, 0x31443c}, WARNING{0xa9701e, 0xe0a552}, PRESSED{0xe1eee7, 0x294037};
enum Action { BACK, REFRESH, CHOOSE_CITY };
constexpr int CITY_NAME_W = 196;
constexpr int LIST_X = 48, LIST_Y = 82, LIST_WIDTH = 264, LIST_HEIGHT = 220, ROW_H = 54, ROW_GAP = 6;
constexpr int NOTE_W = 240, CREDIT_Y = 312;
void single_line(lv_obj_t *object)
{
    lv_label_set_long_mode(object, LV_LABEL_LONG_DOT);
    lv_obj_set_height(object, lv_obj_get_style_text_font(object, LV_PART_MAIN)->line_height);
}
lv_obj_t *toolbar_button(lv_obj_t *parent, const char *symbol, int x, int id,
                         lv_event_cb_t callback, void *context)
{
    auto *object = button(parent, symbol, x, 40, 36, 36, id, callback, context);
    lv_obj_set_style_radius(object, 8, 0);
    lv_obj_set_style_bg_color(object, lv_color_hex(PAPER), 0);
    lv_obj_set_style_bg_color(object, lv_color_hex(PRESSED), LV_STATE_PRESSED);
    lv_obj_set_style_text_color(lv_obj_get_child(object, 0), lv_color_hex(ACCENT), 0);
    return object;
}
}
namespace esp_brookesia::apps {
Weather *Weather::instance_;
Weather *Weather::requestInstance() { if(!instance_) instance_=new(std::nothrow) Weather; return instance_; }
Weather::Weather():App(tr(TXT_APP_WEATHER),&img_app_weather,true,false,false) {}
Weather::~Weather() { close(); instance_=nullptr; }
bool Weather::init()
{
    // Match RLCD: start the background service when the APP is installed.
    // Keep the APP available for an on-screen retry if task creation fails.
    service_ready_=weather_service_start();
    return true;
}
bool Weather::run() {
    root_=box(lv_screen_active(),0,0,360,360,PAPER,0);
    toolbar_button(root_,LV_SYMBOL_LEFT,76,BACK,event,this);
    label(root_,tr(TXT_APP_WEATHER),120,46,122,&ui_font_20,TEXT);
    refresh_button_=toolbar_button(root_,LV_SYMBOL_REFRESH,248,REFRESH,event,this);
    create_city_button();
    date_=label(root_,"--",66,119,228,&ui_font_12,SECONDARY);
    lv_obj_set_style_text_align(date_,LV_TEXT_ALIGN_CENTER,0); single_line(date_);
    icon_=lv_image_create(root_); lv_image_set_src(icon_,&weather_icons[WEATHER_UNKNOWN]);
    lv_image_set_pivot(icon_,0,0); lv_image_set_scale(icon_,144);
    lv_obj_set_pos(icon_,205,144);
    temp_=label(root_,"-- \xc2\xb0" "C",66,155,148,&lv_font_montserrat_32,TEXT); single_line(temp_);
    condition_=label(root_,tr(TXT_WEATHER_WAITING),66,204,228,&ui_font_16,TEXT);
    lv_obj_set_style_text_align(condition_,LV_TEXT_ALIGN_CENTER,0); single_line(condition_);
    lv_obj_set_ext_click_area(condition_,8);
    lv_obj_set_user_data(condition_,reinterpret_cast<void *>(static_cast<intptr_t>(CHOOSE_CITY)));
    lv_obj_add_event_cb(condition_,event,LV_EVENT_CLICKED,this);
    auto *details=box(root_,66,234,228,60,CARD,10);
    box(details,112,8,1,44,RULE,0);
    label(details,tr(TXT_WEATHER_HUMIDITY),12,8,96,&ui_font_12,SECONDARY);
    label(details,tr(TXT_WEATHER_WIND),126,8,96,&ui_font_12,SECONDARY);
    humidity_=label(details,"-- %",12,28,96,&ui_font_20,TEXT);
    wind_=label(details,"-- m/s",126,25,96,&ui_font_16,TEXT); single_line(wind_);
    direction_=label(details,"--",126,44,96,&ui_font_12,SECONDARY); single_line(direction_);
    status_dot_=box(root_,102,307,6,6,SECONDARY,LV_RADIUS_CIRCLE);
    status_=label(root_,tr(TXT_WEATHER_WAIT_WIFI),114,302,152,&ui_font_12,SECONDARY); single_line(status_);
    message_=label(root_,"",102,322,156,&ui_font_12,SECONDARY);
    lv_obj_set_height(message_,16); lv_label_set_long_mode(message_,LV_LABEL_LONG_SCROLL_CIRCULAR);
    icon_condition_=-1; status_color_=0; view_=WEATHER;
    timer_=lv_timer_create(poll,500,this);
    if(!timer_) { close(); return false; }
    if(!service_ready_) service_ready_=weather_service_start();
    refresh(); return true;
}
// The city name with a mark that it can be changed, as one large touch target.
void Weather::create_city_button() {
    city_button_=box(root_,66,80,228,36,PAPER,8);
    lv_obj_add_flag(city_button_,LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_bg_color(city_button_,lv_color_hex(PRESSED),LV_STATE_PRESSED);
    lv_obj_set_user_data(city_button_,reinterpret_cast<void *>(static_cast<intptr_t>(CHOOSE_CITY)));
    lv_obj_add_event_cb(city_button_,event,LV_EVENT_CLICKED,this);
    lv_obj_set_flex_flow(city_button_,LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(city_button_,LV_FLEX_ALIGN_CENTER,LV_FLEX_ALIGN_CENTER,LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(city_button_,8,0);
    city_=label(city_button_,tr(TXT_WEATHER_CITY),0,0,LV_SIZE_CONTENT,&ui_font_24,TEXT);
    lv_obj_set_style_max_width(city_,CITY_NAME_W,0); single_line(city_);
    label(city_button_,LV_SYMBOL_DOWN,0,0,LV_SIZE_CONTENT,&ui_font_16,ACCENT);
}
void Weather::refresh() {
    if(!service_ready_) { text(condition_,tr(TXT_WEATHER_UNAVAILABLE)); text(status_,tr(TXT_WEATHER_UNAVAILABLE)); text(message_,tr(TXT_WEATHER_TAP_REFRESH)); return; }
    weather_snapshot_t s={}; weather_service_get_snapshot(&s);
    const bool no_place=s.state==WEATHER_NO_PLACE;
    text(city_,s.data.city[0]?s.data.city:tr(TXT_WEATHER_CITY)); text(date_,s.data.date[0]?s.data.date:"--");
    lv_obj_set_flag(condition_,LV_OBJ_FLAG_CLICKABLE,no_place);
    lv_obj_set_style_text_color(condition_,lv_color_hex(no_place?ACCENT:TEXT),0);
    lv_obj_set_flag(status_dot_,LV_OBJ_FLAG_HIDDEN,no_place);
    int icon = WEATHER_UNKNOWN;
    if(s.cached) {
        char v[64]; snprintf(v,sizeof(v),"%s\xc2\xb0" "C",s.data.temp); text(temp_,ui_decimal(v));
        // Keep unusually long readings inside the temperature and wind columns.
        const lv_font_t *temperature_font=std::strlen(s.data.temp)>5?&ui_font_24:&lv_font_montserrat_32;
        if(lv_obj_get_style_text_font(temp_,LV_PART_MAIN)!=temperature_font)
            lv_obj_set_style_text_font(temp_,temperature_font,0);
        text(condition_,s.data.weather);
        snprintf(v,sizeof(v),"%s %%",s.data.humi); text(humidity_,v);
        snprintf(v,sizeof(v),"%s m/s",s.data.wind_speed); text(wind_,ui_decimal(v));
        const lv_font_t *wind_font=std::strlen(s.data.wind_speed)>4?&ui_font_14:&ui_font_16;
        if(lv_obj_get_style_text_font(wind_,LV_PART_MAIN)!=wind_font)
            lv_obj_set_style_text_font(wind_,wind_font,0);
        snprintf(v,sizeof(v),"%s",s.data.wind_dir); text(direction_,v);
        if(s.data.condition>=WEATHER_UNKNOWN && s.data.condition<WEATHER_ICON_COUNT) icon=s.data.condition;
    } else {
        text(temp_,"-- \xc2\xb0" "C"); text(humidity_,"-- %"); text(wind_,"-- m/s"); text(direction_,"--");
        text(condition_,tr(no_place?TXT_WEATHER_CHOOSE:
                           s.state==WEATHER_LOADING?TXT_WEATHER_GETTING:
                           s.state==WEATHER_ERROR?TXT_WEATHER_UNAVAILABLE:TXT_WEATHER_WAIT_WIFI));
    }
    if(icon_condition_!=icon) { lv_image_set_src(icon_,&weather_icons[icon]); icon_condition_=icon; }
    const char *status=tr(TXT_WEATHER_LIVE), *message="";
    uint32_t color=ACCENT;
    switch(s.state) {
    case WEATHER_NO_PLACE:
        status=""; break;
    case WEATHER_WAIT_NETWORK:
        status=tr(s.cached?TXT_WEATHER_OFFLINE:TXT_WEATHER_WAIT_WIFI);
        message=tr(TXT_WEATHER_CONNECT); color=SECONDARY; break;
    case WEATHER_LOADING:
        status=tr(s.cached?TXT_WEATHER_UPDATING_SAVED:TXT_WEATHER_UPDATING); break;
    case WEATHER_ERROR:
        status=tr(s.cached?TXT_WEATHER_SAVED:TXT_WEATHER_UNAVAILABLE);
        message=s.message; color=WARNING; break;
    case WEATHER_READY: break;
    }
    // The licence of the data asks for a credit next to it.
    if(s.cached && !message[0]) message="Open-Meteo.com";
    text(status_,status); text(message_,message);
    if(status_color_!=color) {
        lv_obj_set_style_bg_color(status_dot_,lv_color_hex(color),0);
        lv_obj_set_style_text_color(status_,lv_color_hex(color),0);
        status_color_=color;
    }
    enabled(refresh_button_,s.state!=WEATHER_LOADING && !no_place);
}
void Weather::choose_city() {
    if(!keyboard_.is_open() &&
       !keyboard_.open(root_,WifiKeyboard::Purpose::NAME,tr(TXT_WEATHER_CITY),tr(TXT_WEATHER_SEARCH),
                       submit_city,cancel_keyboard,this)) return;
    keyboard_.show();
    view_=KEYBOARD;
}
void Weather::submit_city(void *context,const char *text) {
    auto *a=static_cast<Weather *>(context);
    weather_service_search(text);
    a->keyboard_.hide(); // keeps the text for another try
    a->show_results();
}
// Also called for an idle keyboard that is hidden behind the results.
void Weather::cancel_keyboard(void *context) {
    auto *a=static_cast<Weather *>(context);
    a->keyboard_.close();
    if(a->view_==KEYBOARD) a->view_=WEATHER;
}
void Weather::show_results() {
    close_results();
    view_=RESULTS;
    results_=box(root_,0,0,360,360,PAPER,0);
    lv_obj_add_flag(results_,LV_OBJ_FLAG_CLICKABLE); // swallows touches meant for the page behind
    toolbar_button(results_,LV_SYMBOL_LEFT,76,BACK,event,this);
    label(results_,tr(TXT_WEATHER_CITY),120,46,122,&ui_font_20,TEXT);
    list_=box(results_,LIST_X,LIST_Y,LIST_WIDTH,LIST_HEIGHT,PAPER,0);
    lv_obj_add_flag(list_,static_cast<lv_obj_flag_t>(LV_OBJ_FLAG_SCROLLABLE|LV_OBJ_FLAG_CLICKABLE)); // drags between rows scroll too
    lv_obj_remove_flag(list_,static_cast<lv_obj_flag_t>(LV_OBJ_FLAG_GESTURE_BUBBLE|LV_OBJ_FLAG_SCROLL_CHAIN));
    lv_obj_set_scroll_dir(list_,LV_DIR_VER);
    lv_obj_set_scrollbar_mode(list_,LV_SCROLLBAR_MODE_ACTIVE);
    note_=label(results_,tr(TXT_WEATHER_SEARCHING),(360-NOTE_W)/2,160,NOTE_W,&ui_font_16,SECONDARY);
    lv_obj_set_style_text_align(note_,LV_TEXT_ALIGN_CENTER,0);
    auto *credit=label(results_,"GeoNames",(360-NOTE_W)/2,CREDIT_Y,NOTE_W,&ui_font_12,SECONDARY);
    lv_obj_set_style_text_align(credit,LV_TEXT_ALIGN_CENTER,0);
    results_shown_=false;
    refresh_results();
}
void Weather::refresh_results() {
    if(results_shown_) return;
    weather_service_get_search(&found_);
    if(found_.state==WEATHER_SEARCH_BUSY) return;
    results_shown_=true;
    if(found_.state==WEATHER_SEARCH_ERROR) { text(note_,tr(TXT_WEATHER_SEARCH_FAILED)); return; }
    if(!found_.count) { text(note_,tr(TXT_WEATHER_NOT_FOUND)); return; }
    lv_obj_add_flag(note_,LV_OBJ_FLAG_HIDDEN);
    for(int i=0;i<found_.count;++i) add_place(i);
    drum_scroll_attach(list_);
}
void Weather::add_place(int index) {
    const weather_place_t &place=found_.places[index];
    auto *row=box(list_,0,index*(ROW_H+ROW_GAP),LIST_WIDTH,ROW_H,CARD,10);
    lv_obj_add_flag(row,LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_bg_color(row,lv_color_hex(PRESSED),LV_STATE_PRESSED);
    lv_obj_set_user_data(row,reinterpret_cast<void *>(static_cast<intptr_t>(index)));
    lv_obj_add_event_cb(row,pick,LV_EVENT_CLICKED,this);
    auto *name=label(row,place.name,12,place.area[0]?6:16,LIST_WIDTH-24,&ui_font_20,TEXT);
    lv_obj_set_style_text_align(name,LV_TEXT_ALIGN_CENTER,0); single_line(name);
    auto *area=label(row,place.area,12,31,LIST_WIDTH-24,&ui_font_14,SECONDARY);
    lv_obj_set_style_text_align(area,LV_TEXT_ALIGN_CENTER,0); single_line(area);
}
void Weather::pick(lv_event_t *e) {
    auto *a=static_cast<Weather *>(lv_event_get_user_data(e));
    weather_service_set_place(&a->found_.places[action(e)]);
    a->leave_city_choice();
    a->refresh();
}
void Weather::close_results() {
    if(results_) lv_obj_delete(results_);
    results_=list_=note_=nullptr;
}
// Back to the weather view from any step of the city choice.
void Weather::leave_city_choice() {
    keyboard_.close();
    weather_service_cancel_search();
    close_results();
    view_=WEATHER;
}
bool Weather::back() {
    if(view_==RESULTS) {
        weather_service_cancel_search();
        close_results();
        view_=WEATHER;
        choose_city(); // with the typed text, unless the idle keyboard has wiped it
        return true;
    }
    if(view_==KEYBOARD) { leave_city_choice(); return true; }
    return notifyCoreClosed();
}
void Weather::event(lv_event_t *e) {
    auto *a=static_cast<Weather *>(lv_event_get_user_data(e));
    if(action(e)==BACK) { a->back(); return; }
    if(action(e)==CHOOSE_CITY) { a->choose_city(); return; }
    if(!a->service_ready_) a->service_ready_=weather_service_start();
    weather_service_request_refresh(); a->refresh();
}
void Weather::poll(lv_timer_t *t) {
    auto *a=static_cast<Weather *>(lv_timer_get_user_data(t));
    a->refresh();
    if(a->view_==RESULTS) a->refresh_results();
}
bool Weather::pause() { if(root_) leave_city_choice(); if(timer_) lv_timer_pause(timer_); return true; }
bool Weather::resume() { if(timer_) lv_timer_resume(timer_); if(root_) refresh(); return true; }
bool Weather::close() {
    if(timer_) { lv_timer_delete(timer_); timer_=nullptr; }
    if(root_) { leave_city_choice(); lv_obj_delete(root_); }
    root_=nullptr; return true;
}
}
