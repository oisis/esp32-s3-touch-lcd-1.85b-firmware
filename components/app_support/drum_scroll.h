/* Menus that scroll as if their entries were on a drum. */
#pragma once
#include "lvgl.h"

#ifdef __cplusplus
extern "C" {
#endif

/* view scrolls vertically. Its entries are its children, or those of its only child. */
void drum_scroll_attach(lv_obj_t *view);

/* Call after entries were added or moved. Cheap when nothing has changed. Contents that fit the
 * view stay flat, and so does a page with something tall on it, such as a QR code. */
void drum_scroll_update(lv_obj_t *view);

#ifdef __cplusplus
}
#endif
