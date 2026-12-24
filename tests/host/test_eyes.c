#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#include "check.h"
#include "eyes.h"

#define PIXELS (EYES_W * EYES_H)
#define GUARD EYES_W
#define GUARD_VALUE 0xA5A5

static uint16_t memory[GUARD + PIXELS + GUARD];
static uint16_t *const strip = memory + GUARD;

static void draw(int openness)
{
    for (int i = 0; i < GUARD + PIXELS + GUARD; ++i) memory[i] = GUARD_VALUE;
    eyes_draw(strip, openness);
    for (int i = 0; i < GUARD; ++i) {
        CHECK(memory[i] == GUARD_VALUE);
        CHECK(memory[GUARD + PIXELS + i] == GUARD_VALUE);
    }
}

/* The sum of the green channel, the finest of the three. */
static long light(void)
{
    long sum = 0;
    for (int i = 0; i < PIXELS; ++i) sum += strip[i] >> 5 & 63;
    return sum;
}

static void test_closed(void)
{
    const int closed[] = {0, -1, -1000};
    for (int c = 0; c < 3; ++c) {
        draw(closed[c]);
        for (int i = 0; i < PIXELS; ++i) CHECK(strip[i] == 0);
    }
}

static void test_shape(void)
{
    static uint16_t open[PIXELS];
    draw(1000);
    memcpy(open, strip, sizeof(open));
    for (int y = 0; y < EYES_H; ++y)
        for (int x = 0; x < EYES_W; ++x) {
            CHECK(strip[y * EYES_W + x] == strip[y * EYES_W + EYES_W - 1 - x]);
            /* The strip sits in the vertical centre of the round screen. */
            const int dx = 2 * x + 1 - EYES_W, dy = 2 * (y + (360 - EYES_H) / 2) + 1 - 360;
            if (dx * dx + dy * dy > 360 * 360) CHECK(strip[y * EYES_W + x] == 0);
        }
    /* The shading does not reach the edges of the strip. */
    for (int x = 0; x < EYES_W; ++x) CHECK(strip[x] == 0 && strip[(EYES_H - 1) * EYES_W + x] == 0);
    draw(5000);
    CHECK(memcmp(open, strip, sizeof(open)) == 0);
}

static void test_growth(void)
{
    long before = 0;
    for (int openness = 0; openness <= 1000; openness += 10) {
        draw(openness);
        const long now = light();
        CHECK(now >= before);
        before = now;
    }
    CHECK(before > 0);
}

static void test_timeline(void)
{
    CHECK(eyes_openness(EYES_OPENING, 0) == 0);
    CHECK(eyes_openness(EYES_OPENING, EYES_OPENING_MS) == 1000);
    CHECK(eyes_openness(EYES_CLOSING, 0) == 1000);
    CHECK(eyes_openness(EYES_CLOSING, EYES_CLOSING_MS) == 0);
    CHECK(eyes_openness(EYES_OPENING, UINT32_MAX) == 1000);
    CHECK(eyes_openness(EYES_CLOSING, UINT32_MAX) == 0);
    for (uint32_t ms = 1; ms <= 1000; ++ms) {
        CHECK(eyes_openness(EYES_OPENING, ms) >= eyes_openness(EYES_OPENING, ms - 1));
        CHECK(eyes_openness(EYES_CLOSING, ms) <= eyes_openness(EYES_CLOSING, ms - 1));
    }
}

static void test_looking(void)
{
    uint32_t starts[20];
    int blinks = 0, closed_ms = 0;
    int before = eyes_openness(EYES_LOOKING, 0);
    CHECK(before == 1000);
    for (uint32_t ms = 1; ms < 60000 && blinks < 20; ++ms) {
        const int now = eyes_openness(EYES_LOOKING, ms);
        CHECK(now >= 0 && now <= 1000);
        if (now < 1000) ++closed_ms;
        if (before == 1000 && now < 1000) starts[blinks++] = ms;
        before = now;
    }
    CHECK(blinks >= 10);
    CHECK(starts[0] >= 2500 && starts[0] < 2520);
    CHECK(closed_ms <= blinks * 350);
    bool irregular = false;
    for (int i = 2; i < blinks; ++i) {
        CHECK(starts[i] - starts[i - 1] >= 2400);
        CHECK(starts[i] - starts[i - 1] <= 5600);
        if (starts[i] - starts[i - 1] != starts[1] - starts[0]) irregular = true;
    }
    CHECK(irregular);
    for (uint32_t back = 0; back < 20000; ++back) {
        const int now = eyes_openness(EYES_LOOKING, UINT32_MAX - back);
        CHECK(now >= 0 && now <= 1000);
    }
}

int main(void)
{
    test_closed();
    test_shape();
    test_growth();
    test_timeline();
    test_looking();
    puts("eyes: all tests passed");
    return 0;
}
