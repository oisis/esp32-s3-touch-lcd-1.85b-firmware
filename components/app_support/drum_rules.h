/* Where a list entry sits on a drum that turns with the list. Plain C without LVGL. */
#pragma once
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define DRUM_SCALE_NONE 256
#define DRUM_OPAQUE 255

typedef struct {
    int scale_x, scale_y; /* 256 is the full size */
    int pivot_y;          /* from the centre of the entry: scaling about it also moves the entry */
    int opacity;          /* 0..255; 0 on the back of the drum */
} drum_place_t;

/* offset: the centre of the entry below the centre of the view, in pixels of the flat list.
 * half_view: half the height of the view. */
drum_place_t drum_place(int offset, int half_view);

typedef struct {
    const uint16_t *pixels; /* RGB565, drawn on the background colour of the view */
    int width, height;
    int left;               /* in the view */
    int offset;             /* as for drum_place() */
} drum_picture_t;

/* Draws the picture of an entry into the pixels of the whole view at its place on the drum. */
void drum_draw(uint16_t *view, int view_width, int view_height, const drum_picture_t *entry, uint16_t background);

#ifdef __cplusplus
}
#endif
