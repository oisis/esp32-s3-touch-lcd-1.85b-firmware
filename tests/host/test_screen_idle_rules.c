#include <stdint.h>
#include "check.h"
#include "screen_idle_rules.h"

/* Every scenario also runs with a clock that wraps around in the middle of it. */
static const uint32_t STARTS[] = {0, 5000, UINT32_MAX - 90000, UINT32_MAX - 45000, UINT32_MAX - 29999, UINT32_MAX - 10, UINT32_MAX};
#define START_COUNT (sizeof(STARTS) / sizeof(STARTS[0]))

#define UPDATE(at) screen_idle_update(&idle, t + (at), false)
#define HOLD(at) screen_idle_update(&idle, t + (at), true)
#define PRESS(at, x, y) screen_idle_touch(&idle, t + (at), true, x, y)
#define RELEASE(at, x, y) screen_idle_touch(&idle, t + (at), false, x, y)

static void test_times(uint32_t t)
{
    screen_idle_t idle;
    screen_idle_init(&idle, t);
    CHECK(UPDATE(0) == SCREEN_IDLE_ACTIVE);
    CHECK(UPDATE(29999) == SCREEN_IDLE_ACTIVE);
    CHECK(UPDATE(30000) == SCREEN_IDLE_DIM);
    CHECK(UPDATE(59999) == SCREEN_IDLE_DIM);
    CHECK(UPDATE(60000) == SCREEN_IDLE_OFF);
    /* Longer than the clock's range. */
    CHECK(UPDATE(0) == SCREEN_IDLE_OFF);
    CHECK(UPDATE(29999) == SCREEN_IDLE_OFF);
    screen_idle_used(&idle, t + 70000);
    CHECK(UPDATE(99999) == SCREEN_IDLE_ACTIVE);
    CHECK(UPDATE(100000) == SCREEN_IDLE_DIM);
    /* A late update goes straight to dark. */
    screen_idle_init(&idle, t);
    CHECK(UPDATE(200000) == SCREEN_IDLE_OFF);
}

static void test_hold(uint32_t t)
{
    screen_idle_t idle;
    screen_idle_init(&idle, t);
    CHECK(HOLD(29000) == SCREEN_IDLE_ACTIVE);
    CHECK(HOLD(300000) == SCREEN_IDLE_ACTIVE);
    CHECK(UPDATE(329999) == SCREEN_IDLE_ACTIVE);
    CHECK(UPDATE(330000) == SCREEN_IDLE_DIM);
    CHECK(HOLD(331000) == SCREEN_IDLE_ACTIVE);
    CHECK(UPDATE(391000) == SCREEN_IDLE_OFF);
    CHECK(HOLD(391100) == SCREEN_IDLE_ACTIVE);
}

static void test_touch(uint32_t t)
{
    screen_idle_t idle;
    screen_idle_init(&idle, t);
    CHECK(!RELEASE(100, 0, 0));
    CHECK(!PRESS(20000, 10, 10));
    CHECK(!PRESS(20015, 20, 10));
    CHECK(!RELEASE(20030, 20, 10));
    CHECK(UPDATE(50029) == SCREEN_IDLE_ACTIVE);
    CHECK(UPDATE(50030) == SCREEN_IDLE_DIM);
    /* Polls without a finger are not use. */
    CHECK(!RELEASE(60000, 20, 10));
    CHECK(UPDATE(80030) == SCREEN_IDLE_OFF);
}

static void test_wake(uint32_t t)
{
    const uint32_t when[] = {30000, 60000}; /* dimmed, dark */
    for (int i = 0; i < 2; ++i) {
        screen_idle_t idle;
        screen_idle_init(&idle, t);
        CHECK(UPDATE(when[i]) != SCREEN_IDLE_ACTIVE);
        CHECK(PRESS(when[i] + 10, 50, 50));
        CHECK(UPDATE(when[i] + 11) == SCREEN_IDLE_ACTIVE);
        CHECK(PRESS(when[i] + 25, 90, 50));
        CHECK(RELEASE(when[i] + 40, 90, 50));
        CHECK(!RELEASE(when[i] + 55, 90, 50));
        CHECK(!PRESS(when[i] + 200, 50, 50));
        CHECK(!RELEASE(when[i] + 215, 50, 50));
    }
}

/* A finger that rests on the glass, or a release that never arrived. */
static void test_still_finger(uint32_t t)
{
    screen_idle_t idle;
    screen_idle_init(&idle, t);
    CHECK(!PRESS(0, 50, 50));
    for (uint32_t at = 0; at <= 60000; at += 1000) {
        CHECK(!PRESS(at, 50, 50));
        UPDATE(at);
    }
    CHECK(idle.state == SCREEN_IDLE_OFF);
    /* The next real touch wakes the screen and is not passed on. */
    CHECK(PRESS(70000, 80, 50));
    CHECK(UPDATE(70001) == SCREEN_IDLE_ACTIVE);
    CHECK(RELEASE(70020, 80, 50));
    CHECK(!PRESS(70100, 80, 50));
    CHECK(!RELEASE(70120, 80, 50));
    /* Lifting the finger wakes the screen too. */
    CHECK(!PRESS(80000, 50, 50));
    CHECK(UPDATE(140000) == SCREEN_IDLE_OFF);
    CHECK(!RELEASE(141000, 50, 50));
    CHECK(UPDATE(141001) == SCREEN_IDLE_ACTIVE);
}

static void test_limit(uint32_t t)
{
    (void)t;
    CHECK(screen_idle_limit(SCREEN_IDLE_ACTIVE) == 100);
    CHECK(screen_idle_limit(SCREEN_IDLE_DIM) == 10);
    CHECK(screen_idle_limit(SCREEN_IDLE_OFF) == 0);
}

int main(void)
{
    static void (*const tests[])(uint32_t) = {test_times, test_hold, test_touch, test_wake, test_still_finger, test_limit};
    for (size_t i = 0; i < sizeof(tests) / sizeof(tests[0]); ++i)
        for (size_t s = 0; s < START_COUNT; ++s) tests[i](STARTS[s]);
    puts("screen_idle_rules: all tests passed");
    return 0;
}
