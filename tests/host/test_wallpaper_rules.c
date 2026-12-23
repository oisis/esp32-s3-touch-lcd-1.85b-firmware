#include <math.h>
#include <stdint.h>
#include <string.h>
#include "check.h"
#include "wallpaper_rules.h"

#define SIZE 360
#define PIXELS (SIZE * SIZE)
#define PICTURES 5
#define GUARD 16
#define GUARD_VALUE 0xa55a

static uint16_t buffer[PIXELS + 2 * GUARD];
static uint16_t *const picture = buffer + GUARD;
static uint16_t pictures[PICTURES][PIXELS];

static void render_guarded(uint8_t id, int size)
{
    for (int i = 0; i < PIXELS + 2 * GUARD; ++i) buffer[i] = GUARD_VALUE;
    wallpaper_rules_render(id, picture, size);
    for (int i = 0; i < GUARD; ++i) CHECK(buffer[i] == GUARD_VALUE && picture[size * size + i] == GUARD_VALUE);
}

static double luminance(uint16_t pixel)
{
    const double r = (pixel >> 11) * 255.0 / 31, g = (pixel >> 5 & 63) * 255.0 / 63, b = (pixel & 31) * 255.0 / 31;
    return sqrt(0.2126 * r * r + 0.7152 * g * g + 0.0722 * b * b);
}

/* The share of pixels brighter than the limit, with one unit for rounding. */
static double share_above(const uint16_t *pixels, size_t count, double limit)
{
    size_t above = 0;
    for (size_t i = 0; i < count; ++i) above += luminance(pixels[i]) > limit + 1;
    return (double)above / count;
}

static void test_render(void)
{
    const int sizes[] = {1, 72, SIZE};
    for (int id = 0; id < PICTURES; ++id) {
        for (int i = 0; i < 3; ++i) render_guarded(id, sizes[i]);
        memcpy(pictures[id], picture, sizeof(pictures[id]));
        CHECK(share_above(picture, PIXELS, 118) <= 0.05);
        for (int other = 0; other < id; ++other) CHECK(memcmp(pictures[id], pictures[other], sizeof(pictures[id])));
    }
    render_guarded(PICTURES, SIZE);
    CHECK(!memcmp(picture, pictures[0], sizeof(pictures[0])));
    render_guarded(255, SIZE);
    CHECK(!memcmp(picture, pictures[0], sizeof(pictures[0])));
}

static void test_dim(void)
{
    const uint16_t bright[] = {0xffff, 0xf800, 0x07e0, 0xffe0, 0x07ff, 0x8410};
    for (size_t c = 0; c < sizeof(bright) / sizeof(bright[0]); ++c) {
        for (int i = 0; i < PIXELS; ++i) picture[i] = bright[c];
        wallpaper_rules_dim(picture, PIXELS);
        CHECK(share_above(picture, PIXELS, 118) == 0);
        CHECK(luminance(picture[0]) > 100);
    }

    /* A dark picture with a few white highlights stays as it is. */
    for (int i = 0; i < PIXELS; ++i) picture[i] = i % 25 ? 0x2104 : 0xffff;
    memcpy(pictures[0], picture, sizeof(pictures[0]));
    wallpaper_rules_dim(picture, PIXELS);
    CHECK(!memcmp(picture, pictures[0], sizeof(pictures[0])));

    picture[0] = 0xffff;
    wallpaper_rules_dim(picture, 0);
    CHECK(picture[0] == 0xffff);
}

int main(void)
{
    test_render();
    test_dim();
    puts("wallpaper_rules: all tests passed");
    return 0;
}
