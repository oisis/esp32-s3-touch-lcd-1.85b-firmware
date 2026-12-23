// Generated wallpaper pictures and the darkening of photos, on RGB565 pixels.
#pragma once
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Draws one of the five pictures, size x size pixels. An unknown id draws picture 0. */
void wallpaper_rules_render(uint8_t id, uint16_t *pixels, int size);
/* Darkens the pixels so that white icon names stay readable. Dark pictures are not changed. */
void wallpaper_rules_dim(uint16_t *pixels, size_t count);

#ifdef __cplusplus
}
#endif
