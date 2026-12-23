// The desktop wallpaper: five generated pictures or one own photo.
#pragma once
#include <stdint.h>
#include "esp_err.h"
#include "lvgl.h"

/* The choice is stored in the settings: 0 to 4 are the generated pictures. */
constexpr uint8_t WALLPAPER_BUILT_IN = 5;
constexpr uint8_t WALLPAPER_PHOTO = 5;
constexpr int WALLPAPER_SIZE = 360;

struct wallpaper_state_t {
    uint8_t selected;
    bool busy;       /* a change is being loaded or saved; new requests are refused */
    bool has_photo;  /* an own photo was saved before */
    esp_err_t error; /* of the last request */
};

/* Shows the saved wallpaper on the desktop screen object. Call once, with the LVGL lock held. */
bool wallpaper_start(lv_obj_t *screen);
wallpaper_state_t wallpaper_state();

/* Call both from the LVGL thread. They return at once; false means busy or not possible. */
bool wallpaper_choose(uint8_t id);
/* Copies 360x360 RGB565 pixels, darkens them if needed, saves and shows them. */
bool wallpaper_set_photo(const uint16_t *pixels);

/* Draws a small preview of a generated picture, size x size RGB565 pixels. */
void wallpaper_preview(uint8_t id, uint16_t *pixels, int size);
