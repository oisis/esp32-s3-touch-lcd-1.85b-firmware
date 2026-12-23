#include "wallpaper_rules.h"

/* White text keeps a contrast of 4.5:1 on a grey of this value or darker. */
#define MAX_LUMINANCE 118
/* Scene coordinates and wave periods: 0 to UNITS covers the picture at every size. */
#define UNITS 1024
#define COUNT_OF(array) (sizeof(array) / sizeof((array)[0]))

typedef struct { uint8_t r, g, b; } color_t;
/* A soft ellipse around (x, y). */
typedef struct { int16_t x, y, rx, ry; color_t color; uint8_t strength; } glow_t;
/* A soft wavy band: `above` and `below` say how far it fades from its middle line. */
typedef struct { int16_t y, height, period, phase, above, below; color_t color; uint8_t strength; } ribbon_t;
/* A vertical gradient with soft shapes on top. Unused shapes have zero strength. */
typedef struct { color_t top, middle, bottom; ribbon_t ribbons[3]; glow_t glows[3]; } scene_t;

static const scene_t scenes[] = {
    { /* Deep blue night */
        .top = {6, 10, 30}, .middle = {14, 30, 72}, .bottom = {8, 16, 40},
        .ribbons = {{800, 60, 1400, 100, 90, 500, {4, 9, 26}, 230},
                    {900, 50, 900, 600, 30, 400, {3, 6, 18}, 240}},
        .glows = {{760, 230, 560, 520, {52, 92, 170}, 200},
                  {140, 650, 620, 420, {40, 48, 128}, 170},
                  {760, 230, 110, 110, {130, 160, 220}, 100}},
    },
    { /* Teal aurora */
        .top = {4, 12, 26}, .middle = {6, 30, 42}, .bottom = {3, 10, 18},
        .ribbons = {{470, 130, 1500, 80, 420, 90, {26, 150, 124}, 210},
                    {640, 100, 1100, 560, 330, 80, {18, 112, 138}, 190},
                    {300, 90, 900, 300, 260, 70, {58, 70, 140}, 150}},
        .glows = {{512, 1150, 800, 420, {10, 66, 70}, 180}},
    },
    { /* Violet dusk */
        .top = {24, 14, 52}, .middle = {84, 40, 108}, .bottom = {30, 16, 50},
        .ribbons = {{770, 70, 1300, 700, 24, 420, {44, 22, 70}, 240},
                    {880, 60, 1000, 150, 24, 380, {20, 11, 36}, 250}},
        .glows = {{512, 720, 700, 380, {176, 78, 116}, 210},
                  {512, 730, 240, 220, {214, 118, 104}, 180},
                  {120, 160, 520, 420, {44, 38, 112}, 150}},
    },
    { /* Warm amber */
        .top = {44, 20, 16}, .middle = {118, 62, 24}, .bottom = {46, 22, 14},
        .ribbons = {{420, 110, 1600, 850, 300, 60, {164, 94, 30}, 150},
                    {640, 120, 1300, 300, 30, 360, {86, 38, 20}, 220},
                    {830, 80, 1100, 750, 30, 360, {42, 18, 14}, 240}},
        .glows = {{780, 250, 520, 520, {190, 122, 44}, 190},
                  {120, 180, 500, 500, {104, 32, 34}, 170}},
    },
    { /* Graphite */
        .top = {34, 37, 43}, .middle = {52, 56, 64}, .bottom = {20, 22, 27},
        .ribbons = {{520, 150, 1700, 380, 24, 440, {30, 33, 40}, 210},
                    {730, 110, 1400, 900, 24, 440, {17, 19, 24}, 230},
                    {360, 130, 1500, 0, 280, 24, {76, 82, 94}, 130}},
        .glows = {{260, 180, 640, 560, {92, 98, 112}, 150}},
    },
};

/* A smooth wave from -256 to 256 with a period of UNITS. */
static int wave(int t)
{
    t &= UNITS - 1;
    const int half = t & (UNITS / 2 - 1);
    const int value = half * (UNITS / 2 - half) / 256;
    return t < UNITS / 2 ? value : -value;
}

/* Moves a colour (channels in 1/16 steps) towards `to`; closeness 256 means full strength. */
static void blend(int rgb[3], color_t to, int strength, int closeness)
{
    const int alpha = strength * closeness * closeness >> 16;
    rgb[0] += (to.r * 16 - rgb[0]) * alpha / 256;
    rgb[1] += (to.g * 16 - rgb[1]) * alpha / 256;
    rgb[2] += (to.b * 16 - rgb[2]) * alpha / 256;
}

static void add_ribbon(int rgb[3], const ribbon_t *ribbon, int u, int v)
{
    if (!ribbon->strength) return;
    const int middle = ribbon->y + ribbon->height * wave(u * UNITS / ribbon->period + ribbon->phase) / 256;
    const int distance = v - middle;
    const int closeness = 256 - (distance < 0 ? -distance * 256 / ribbon->above : distance * 256 / ribbon->below);
    if (closeness > 0) blend(rgb, ribbon->color, ribbon->strength, closeness);
}

static void add_glow(int rgb[3], const glow_t *glow, int u, int v)
{
    if (!glow->strength) return;
    const int dx = (u - glow->x) * 256 / glow->rx;
    const int dy = (v - glow->y) * 256 / glow->ry;
    const int closeness = 256 - (dx * dx + dy * dy) / 256;
    if (closeness > 0) blend(rgb, glow->color, glow->strength, closeness);
}

static void scene_color(const scene_t *scene, int u, int v, int rgb[3])
{
    const int half = UNITS / 2;
    const color_t from = v < half ? scene->top : scene->middle;
    const color_t to = v < half ? scene->middle : scene->bottom;
    const int step = v < half ? v : v - half;
    rgb[0] = from.r * 16 + (to.r - from.r) * 16 * step / half;
    rgb[1] = from.g * 16 + (to.g - from.g) * 16 * step / half;
    rgb[2] = from.b * 16 + (to.b - from.b) * 16 * step / half;
    for (size_t i = 0; i < COUNT_OF(scene->glows); ++i) add_glow(rgb, &scene->glows[i], u, v);
    for (size_t i = 0; i < COUNT_OF(scene->ribbons); ++i) add_ribbon(rgb, &scene->ribbons[i], u, v);
}

/* Reduces a channel (0 to 255 in 1/16 steps) to `levels`, with an ordered dithering threshold. */
static int dither(int value, int levels, int threshold)
{
    const int full = 255 * 16;
    return (value * levels + (2 * threshold + 1) * full / 32) / full;
}

void wallpaper_rules_render(uint8_t id, uint16_t *pixels, int size)
{
    static const uint8_t bayer[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};
    const scene_t *scene = &scenes[id < COUNT_OF(scenes) ? id : 0];
    for (int y = 0; y < size; ++y) {
        const int v = (2 * y + 1) * (UNITS / 2) / size;
        for (int x = 0; x < size; ++x) {
            const int u = (2 * x + 1) * (UNITS / 2) / size;
            int rgb[3];
            scene_color(scene, u, v, rgb);
            const int threshold = bayer[y & 3][x & 3];
            *pixels++ = (uint16_t)(dither(rgb[0], 31, threshold) << 11 |
                                   dither(rgb[1], 63, threshold) << 5 |
                                   dither(rgb[2], 31, threshold));
        }
    }
}

static unsigned square_root(uint32_t value)
{
    unsigned root = 0;
    for (unsigned bit = 128; bit; bit >>= 1)
        if ((root + bit) * (root + bit) <= value) root += bit;
    return root;
}

/* The grey value, 0 to 255, that looks as bright as the pixel. Squaring the
 * channels stands in for the display gamma, so saturated colours count in full. */
static unsigned luminance(uint16_t pixel)
{
    const unsigned r5 = pixel >> 11, g6 = pixel >> 5 & 63, b5 = pixel & 31;
    const unsigned r = r5 << 3 | r5 >> 2, g = g6 << 2 | g6 >> 4, b = b5 << 3 | b5 >> 2;
    return square_root((54 * r * r + 183 * g * g + 19 * b * b) >> 8);
}

/* 95 % of the pixels are not brighter than this; a few highlights do not count. */
static unsigned bright_level(const uint16_t *pixels, size_t count)
{
    uint32_t histogram[256] = {0};
    for (size_t i = 0; i < count; ++i) ++histogram[luminance(pixels[i])];
    const size_t wanted = count - count / 20;
    size_t seen = 0;
    unsigned level = 0;
    while (level < 255 && (seen += histogram[level]) < wanted) ++level;
    return level;
}

void wallpaper_rules_dim(uint16_t *pixels, size_t count)
{
    if (!count) return;
    const unsigned level = bright_level(pixels, count);
    if (level <= MAX_LUMINANCE) return;
    const unsigned scale = MAX_LUMINANCE * 256 / level;
    for (size_t i = 0; i < count; ++i) {
        const unsigned pixel = pixels[i];
        const unsigned r = (pixel >> 11) * scale / 256;
        const unsigned g = (pixel >> 5 & 63) * scale / 256;
        const unsigned b = (pixel & 31) * scale / 256;
        pixels[i] = (uint16_t)(r << 11 | g << 5 | b);
    }
}
