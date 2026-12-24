// Modified from the Waveshare factory application; see NOTICE.
#pragma once
#include "lvgl.h"
#include "ui_fonts.h"
#include "ui_theme.h"
#include "bsp/esp-bsp.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include "freertos/idf_additions.h"
#include "esp_heap_caps.h"
#include <atomic>
#include <cstring>

namespace app_ui {
constexpr ThemeColor BG=ui_theme::BACKGROUND, INK=ui_theme::INK, MUTED=ui_theme::MUTED, BLUE=ui_theme::ACCENT;
constexpr ThemeColor PANEL=ui_theme::PANEL, PANEL_PRESSED=ui_theme::PANEL_PRESSED, TRACK=ui_theme::TRACK;
inline lv_obj_t *box(lv_obj_t *parent,int x,int y,int w,int h,uint32_t color=PANEL,int radius=8) {
    auto *o=lv_obj_create(parent); lv_obj_remove_style_all(o);
    lv_obj_set_pos(o,x,y); lv_obj_set_size(o,w,h);
    lv_obj_set_style_bg_color(o,lv_color_hex(color),0); lv_obj_set_style_bg_opa(o,LV_OPA_COVER,0);
    lv_obj_set_style_radius(o,radius,0); lv_obj_remove_flag(o,LV_OBJ_FLAG_SCROLLABLE|LV_OBJ_FLAG_CLICKABLE); return o;
}
inline lv_obj_t *label(lv_obj_t *p,const char *s,int x,int y,int w=296,const lv_font_t *font=&ui_font_16,uint32_t color=INK) {
    auto *o=lv_label_create(p); lv_obj_set_pos(o,x,y); lv_obj_set_width(o,w);
    lv_obj_set_style_text_font(o,font,0); lv_obj_set_style_text_color(o,lv_color_hex(color),0);
    lv_label_set_text(o,s); lv_obj_remove_flag(o,LV_OBJ_FLAG_CLICKABLE); return o;
}
inline void text(lv_obj_t *o,const char *s) { if(o && std::strcmp(lv_label_get_text(o),s)) lv_label_set_text(o,s); }
inline lv_obj_t *button(lv_obj_t *p,const char *s,int x,int y,int w,int h,int action,lv_event_cb_t cb,void *ctx,bool primary=false) {
    auto *o=box(p,x,y,w,h,primary?BLUE:PANEL,8); lv_obj_add_flag(o,LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_bg_color(o,lv_color_hex(primary?ui_theme::ACCENT_PRESSED:PANEL_PRESSED),LV_STATE_PRESSED);
    lv_obj_set_style_opa(o,LV_OPA_40,LV_STATE_DISABLED);
    lv_obj_set_user_data(o,reinterpret_cast<void *>(static_cast<intptr_t>(action)));
    lv_obj_add_event_cb(o,cb,LV_EVENT_CLICKED,ctx);
    auto *l=label(o,s,0,0,w,&ui_font_16,primary?0xffffff:INK);
    lv_obj_set_style_text_align(l,LV_TEXT_ALIGN_CENTER,0); lv_obj_center(l); return o;
}
inline int action(lv_event_t *e) { return static_cast<int>(reinterpret_cast<intptr_t>(lv_obj_get_user_data(static_cast<lv_obj_t *>(lv_event_get_target(e))))); }
inline void enabled(lv_obj_t *o,bool yes) { if(yes) lv_obj_remove_state(o,LV_STATE_DISABLED); else lv_obj_add_state(o,LV_STATE_DISABLED); }
inline lv_obj_t *screen(const char *title,lv_event_cb_t cb,void *ctx) {
    auto *root=box(lv_screen_active(),0,0,BSP_LCD_H_RES,BSP_LCD_V_RES,BG,0);
    button(root,LV_SYMBOL_LEFT,76,40,36,36,0,cb,ctx);
    auto *heading=label(root,title,118,46,166,&ui_font_20);
    lv_label_set_long_mode(heading,LV_LABEL_LONG_DOT);
    return root;
}
}

// BOOT belongs to the system: standby, the assistant, switching off. The app in front may take the
// short presses for itself; then neither standby nor the assistant happens. LVGL task only.
class BootPress {
public:
    using Handler=void (*)(void *context);
    // Call from run() and resume(). The handler may be null.
    static void claim(Handler handler,void *context) { claimed_=true; handler_=handler; context_=context; }
    // Call from pause() and close(). Another owner's claim is left alone.
    static void release(void *context) { if(context==context_) { claimed_=false; handler_=nullptr; context_=nullptr; } }
    static bool claimed() { return claimed_; }
    static void deliver() { if(handler_) handler_(context_); }
private:
    static inline bool claimed_=false;
    static inline Handler handler_=nullptr;
    static inline void *context_=nullptr;
};

// Workers never call LVGL or take its lock. Closing an APP joins the worker
// before deleting buffers; all input/decoder/hardware resources have one owner.
class AppWorker {
public:
    virtual ~AppWorker() { configASSERT(!active_); }
    // Flash filesystem users must select an internal stack: Flash operations
    // may disable the cache that makes a PSRAM stack accessible.
    bool start(const char *name,uint32_t stack=6144,UBaseType_t priority=2,
               uint32_t stack_caps=MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT) {
        if(active_) return true;
        stop_=false; active_=true;
        if(xTaskCreatePinnedToCoreWithCaps(entry,name,stack,this,priority,nullptr,tskNO_AFFINITY,
                                         stack_caps)!=pdPASS) { active_=false; return false; }
        return true;
    }
    void stop() { stop_=true; while(active_) vTaskDelay(pdMS_TO_TICKS(10)); }
    // While nothing is shown, rest() waits long enough for the chip to sleep in between.
    static void setUnseen(bool unseen) { unseen_=unseen; }
protected:
    bool stopping() const { return stop_.load(); }
    // The pause of a worker loop that only serves what is on the screen.
    static void rest(uint32_t ms) { vTaskDelay(pdMS_TO_TICKS(unseen_.load() && ms<250 ? 250 : ms)); }
    virtual void work()=0;
private:
    static void entry(void *p) { auto *w=static_cast<AppWorker *>(p); w->work(); w->active_=false; vTaskDeleteWithCaps(nullptr); }
    std::atomic<bool> stop_{false},active_{false};
    static inline std::atomic<bool> unseen_{false};
};
