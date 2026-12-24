#include "drum_rules.h"

#include <math.h>
#include <stdlib.h>

#define EDGE_ANGLE 1.08f  /* radians, 62 degrees: how far the drum has turned away at the edge of the view */
#define BACK_ANGLE 1.45f  /* from here on an entry is too flat to see */
#define NARROWING 0.22f   /* what lies farther back looks smaller */
/* Fading starts only near the edge: in RGB565 a white entry that is almost opaque looks green. */
#define FADE_FROM 0.30f
#define FADING 1.2f

drum_place_t drum_place(int offset, int half_view)
{
    drum_place_t place = {DRUM_SCALE_NONE, DRUM_SCALE_NONE, 0, DRUM_OPAQUE};
    if (half_view <= 0) return place;
    const float radius = half_view / sinf(EDGE_ANGLE);
    const float angle = offset / radius;
    if (fabsf(angle) >= BACK_ANGLE) {
        place.opacity = 0;
        return place;
    }
    const float away = 1.0f - cosf(angle);
    const int lost = (int)lroundf(DRUM_SCALE_NONE * away);
    if (lost == 0) return place;
    place.scale_x = DRUM_SCALE_NONE - (int)lroundf(DRUM_SCALE_NONE * NARROWING * away);
    place.scale_y = DRUM_SCALE_NONE - lost;
    /* The curve brings the entry closer to the centre of the view than it is in the flat list. */
    const float shift = radius * sinf(angle) - offset;
    place.pivot_y = (int)lroundf(shift * DRUM_SCALE_NONE / lost);
    if (away > FADE_FROM) place.opacity = DRUM_OPAQUE - (int)lroundf(DRUM_OPAQUE * FADING * (away - FADE_FROM));
    return place;
}

/* Green moves out of the way of red and blue, so that one multiplication blends all three. */
static inline uint32_t spread(uint16_t pixel) { return (pixel | (uint32_t)pixel << 16) & 0x07E0F81Fu; }
static inline uint16_t packed(uint32_t spread) { return (uint16_t)(spread | spread >> 16); }
/* weight of b: 0..32 */
static inline uint32_t blend(uint32_t a, uint32_t b, uint32_t weight)
{
    return ((a * (32 - weight) + b * weight) >> 5) & 0x07E0F81Fu;
}

static float limited(float value, float highest)
{
    return value < 0.0f ? 0.0f : value > highest ? highest : value;
}

void drum_draw(uint16_t *view, int view_width, int view_height, const drum_picture_t *entry, uint16_t background)
{
    const int half_view = view_height / 2, w = entry->width, h = entry->height;
    const drum_place_t place = drum_place(entry->offset, half_view);
    if (place.opacity == 0 || w <= 0 || h <= 0) return;
    const float sx = place.scale_x / (float)DRUM_SCALE_NONE, sy = place.scale_y / (float)DRUM_SCALE_NONE;
    /* The edges of the entry in the view. */
    const float middle = half_view + entry->offset + place.pivot_y * (1.0f - sy);
    const float top = middle - h * sy / 2, left = entry->left + w * (1.0f - sx) / 2;
    const int y_from = top > 0 ? (int)lroundf(top) : 0, y_to = (int)lroundf(top + h * sy);
    const int x_from = left > 0 ? (int)lroundf(left) : 0, x_to = (int)lroundf(left + w * sx);
    const uint32_t behind = spread(background), opacity = (uint32_t)(place.opacity * 32 + 127) / 255;
    /* Positions along a row, in 1/65536 pixel of the picture. */
    const int32_t step = (int32_t)(65536.0f / sx);
    const int32_t first = (int32_t)(((x_from + 0.5f - left) / sx - 0.5f) * 65536.0f), last = (w - 1) * 65536;
    for (int y = y_from; y < y_to && y < view_height; ++y) {
        const float from = limited((y + 0.5f - top) / sy - 0.5f, h - 1);
        const int row = (int)from;
        const uint32_t down = (uint32_t)((from - row) * 32.0f);
        const uint16_t *upper = entry->pixels + row * w, *lower = row + 1 < h ? upper + w : upper;
        int32_t position = first;
        for (int x = x_from; x < x_to && x < view_width; ++x, position += step) {
            const int32_t at = position < 0 ? 0 : position > last ? last : position;
            const int column = at >> 16, next = column + 1 < w ? column + 1 : column;
            const uint32_t right = (uint32_t)(at >> 11) & 31;
            uint32_t pixel = spread(upper[column]);
            /* Most of an entry is one colour. */
            if (upper[next] != upper[column] || lower[column] != upper[column] || lower[next] != upper[column])
                pixel = blend(blend(pixel, spread(upper[next]), right),
                              blend(spread(lower[column]), spread(lower[next]), right), down);
            if (opacity < 32) pixel = blend(behind, pixel, opacity);
            view[y * view_width + x] = packed(pixel);
        }
    }
}
