#include <math.h>
#include <stdlib.h>
#include "check.h"
#include "drum_rules.h"

#define HALF 105

/* Where a point of the entry is seen, from the centre of the view. */
static float seen(int offset, float from_centre)
{
    const drum_place_t place = drum_place(offset, HALF);
    return offset + place.pivot_y + (from_centre - place.pivot_y) * place.scale_y / 256.0f;
}

/* An entry in the middle is copied as it is. Anywhere else nothing is written outside the view, and
 * the picture is not read outside its own pixels (AddressSanitizer). */
static void test_draw(void)
{
    enum { W = 248, H = 210, EW = 240, EH = 44, GUARD = 500, PAPER = 0xF7BF };
    uint16_t *memory = malloc((W * H + 2 * GUARD) * 2), *view = memory + GUARD, *entry = malloc(EW * EH * 2);
    for (int i = 0; i < EW * EH; ++i) entry[i] = (uint16_t)(i * 2654435761u >> 16);
    for (int offset = -400; offset <= 400; ++offset) {
        for (int i = 0; i < W * H + 2 * GUARD; ++i) memory[i] = PAPER;
        const drum_picture_t picture = {entry, EW, EH, 4, offset};
        drum_draw(view, W, H, &picture, PAPER);
        for (int i = 0; i < GUARD; ++i) CHECK(memory[i] == PAPER && view[W * H + i] == PAPER);
        int rows = 0;
        for (int y = 0; y < H; ++y) {
            bool drawn = false;
            for (int x = 0; x < W; ++x) drawn |= view[y * W + x] != PAPER;
            rows += drawn;
        }
        const drum_place_t place = drum_place(offset, H / 2);
        CHECK(rows <= EH * place.scale_y / 256 + 1);
        if (abs(offset) < 60) CHECK(rows >= EH * place.scale_y / 256 - 1);
        if (!place.opacity) CHECK(rows == 0);
        if (offset) continue;
        for (int y = 0; y < EH; ++y)
            for (int x = 0; x < EW; ++x) CHECK(view[(y + H / 2 - EH / 2) * W + 4 + x] == entry[y * EW + x]);
    }
    /* One colour stays that colour. */
    for (int i = 0; i < EW * EH; ++i) entry[i] = 0xFFFF;
    const drum_picture_t white = {entry, EW, EH, 4, 40};
    drum_draw(view, W, H, &white, PAPER);
    CHECK(view[140 * W + 124] == 0xFFFF);
    free(memory);
    free(entry);
}

int main(void)
{
    const drum_place_t middle = drum_place(0, HALF);
    CHECK(middle.scale_x == 256 && middle.scale_y == 256 && middle.pivot_y == 0 && middle.opacity == 255);
    for (int offset = 1; offset < 2000; ++offset) {
        const drum_place_t below = drum_place(offset, HALF), above = drum_place(-offset, HALF);
        CHECK(below.scale_x == above.scale_x && below.scale_y == above.scale_y);
        CHECK(below.pivot_y == -above.pivot_y && below.opacity == above.opacity);
        CHECK(below.scale_y > 0 && below.scale_x >= below.scale_y && below.scale_x <= 256);
        if (!below.opacity) {
            /* Only what the flat list would not show either is hidden, with entries up to 100 high. */
            CHECK(offset - 50 >= HALF);
            continue;
        }
        const drum_place_t before = drum_place(offset - 1, HALF);
        CHECK(below.scale_y <= before.scale_y && below.opacity <= before.opacity);
        /* Entries keep their order and come closer to the centre. */
        CHECK(seen(offset, 0) <= offset + 0.6f);
        CHECK(seen(offset, 0) >= seen(offset - 1, 0) - 1.0f);
    }
    /* Neighbours of 44 pixels with a gap of 6 do not overlap. */
    for (int offset = -160; offset <= 110; ++offset) {
        if (!drum_place(offset, HALF).opacity || !drum_place(offset + 50, HALF).opacity) continue;
        CHECK(seen(offset, 22) <= seen(offset + 50, -22) + 1.5f);
    }
    CHECK(drum_place(50, 0).opacity == 255);
    test_draw();
    puts("drum_rules: all tests passed");
    return 0;
}
