// The Tailscale page inside Settings: switch, login QR code, state, peers and log out.
#pragma once
#include "lvgl.h"
#include "tailscale_service.h"

namespace esp_brookesia::apps {
class TailscaleSetup {
public:
    void open(lv_obj_t *body);
    void refresh();
    /* Leaves the log out question. False on the page itself. */
    bool back();
    /* Call before the body given to open() is deleted or reused. Safe twice. */
    void close();
private:
    static void event(lv_event_t *event);
    void build();
    void build_page();
    void build_confirm();
    void add_login_code(lv_obj_t *list);
    void add_connection(lv_obj_t *list);

    lv_obj_t *body_ = nullptr;
    tailscale_snapshot_t shown_ = {}; /* what the objects were built from */
    bool confirm_ = false;
};
}
