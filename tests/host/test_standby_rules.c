#include <stdint.h>
#include "check.h"
#include "standby_rules.h"

/* Every scenario also runs with a clock that wraps around in the middle of it. */
static const uint32_t STARTS[] = {0, 5000, UINT32_MAX - 90000, UINT32_MAX - 45000, UINT32_MAX - 29999, UINT32_MAX - 10, UINT32_MAX};
#define START_COUNT (sizeof(STARTS) / sizeof(STARTS[0]))

#define INIT(at) standby_init(&s, t + (at), true, false)
#define UPDATE(at) standby_update(&s, t + (at), false, false)
#define HOLD(at) standby_update(&s, t + (at), true, false)
#define CLAIMED(at) standby_update(&s, t + (at), false, true)
#define PRESS(at, x, y) standby_touch(&s, t + (at), true, x, y)
#define RELEASE(at, x, y) standby_touch(&s, t + (at), false, x, y)
#define DOWN(at) standby_button(&s, t + (at), true, false)
#define UP(at) standby_button(&s, t + (at), false, false)
#define MOVE(at) standby_motion(&s, t + (at))
/* Standby from a short press at the given time: DARK from at + 1100 on. */
#define TO_DARK(at)                                        \
    do {                                                   \
        DOWN(at);                                          \
        UP((at) + 100);                                    \
        UPDATE((at) + 400);                                \
        CHECK(s.state == STANDBY_CLOSING);                 \
        UPDATE((at) + 400 + EYES_CLOSING_MS);              \
        CHECK(s.state == STANDBY_DARK);                    \
    } while (0)

static standby_state_t state_at(standby_t *s, uint32_t now)
{
    standby_update(s, now, false, false);
    return s->state;
}
#define STATE(at) state_at(&s, t + (at))

static void test_times(uint32_t t)
{
    standby_t s;
    INIT(0);
    CHECK(STATE(0) == STANDBY_ACTIVE);
    CHECK(STATE(14999) == STANDBY_ACTIVE);
    CHECK(STATE(15000) == STANDBY_LOOKING);
    CHECK(STATE(59999) == STANDBY_LOOKING);
    CHECK(STATE(60000) == STANDBY_CLOSING);
    CHECK(STATE(60000 + EYES_CLOSING_MS - 1) == STANDBY_CLOSING);
    CHECK(STATE(60000 + EYES_CLOSING_MS) == STANDBY_DARK);
    /* Longer than the clock's range. */
    CHECK(STATE(0) == STANDBY_DARK);
    CHECK(STATE(14999) == STANDBY_DARK);
    standby_used(&s, t + 70000);
    CHECK(STATE(84999) == STANDBY_ACTIVE);
    CHECK(STATE(85000) == STANDBY_LOOKING);
    /* A late update closes the eyes first. */
    INIT(0);
    CHECK(STATE(200000) == STANDBY_CLOSING);
    CHECK(STATE(200000 + EYES_CLOSING_MS) == STANDBY_DARK);
    /* Without eyes the view stays until standby. */
    standby_init(&s, t, false, false);
    CHECK(STATE(59999) == STANDBY_ACTIVE);
    CHECK(STATE(60000) == STANDBY_DARK);
}

/* What the screen shows in the minute without use, seen every 33 ms as on the board: the eyes open
 * at 15 s, blink every 5 s, and the last blink, at 60 s, does not open them again. */
static void test_minute(uint32_t t)
{
    for (uint32_t offset = 0; offset < 33; ++offset) {
        standby_t s;
        INIT(0);
        uint32_t blinks[20];
        int count = 0, before = 0;
        bool open = false;
        for (uint32_t at = offset; at < 62000; at += 33) {
            const standby_state_t state = STATE(at);
            if (state == STANDBY_ACTIVE) continue;
            const int now = state == STANDBY_DARK ? 0
                          : eyes_openness(state == STANDBY_CLOSING ? EYES_CLOSING : EYES_LOOKING, t + at - s.phase_ms);
            if (open && before == 1000 && now < 1000) {
                CHECK(count < 20);
                blinks[count++] = at;
            }
            if (now == 1000) open = true;
            before = now;
        }
        CHECK(count == 9);
        for (int i = 0; i < count; ++i) {
            CHECK(blinks[i] >= 20000 + 5000u * i);
            CHECK(blinks[i] <= 20000 + 5000u * i + 100);
        }
        CHECK(s.state == STANDBY_DARK);
        CHECK(before == 0);
    }
}

static void test_hold(uint32_t t)
{
    standby_t s;
    INIT(0);
    HOLD(14000);
    CHECK(s.state == STANDBY_ACTIVE);
    HOLD(300000);
    CHECK(s.state == STANDBY_ACTIVE);
    CHECK(STATE(314999) == STANDBY_ACTIVE);
    CHECK(STATE(315000) == STANDBY_LOOKING);
    HOLD(316000);
    CHECK(s.state == STANDBY_ACTIVE);
    CHECK(STATE(376000) == STANDBY_CLOSING);
    /* A hold neither stops the closing nor wakes a dark screen. */
    HOLD(376100);
    CHECK(s.state == STANDBY_CLOSING);
    HOLD(377000);
    CHECK(s.state == STANDBY_DARK);
    HOLD(378000);
    CHECK(s.state == STANDBY_DARK);
    /* Nor does it end a showing that a movement started. */
    MOVE(390000);
    HOLD(391000);
    CHECK(s.state == STANDBY_LOOKING);
    HOLD(390000 + STANDBY_LOOK_MS);
    CHECK(s.state == STANDBY_CLOSING);
    /* The button does not care about holds. */
    INIT(0);
    DOWN(100);
    UP(200);
    HOLD(500);
    CHECK(s.state == STANDBY_CLOSING);
}

static void test_touch(uint32_t t)
{
    standby_t s;
    INIT(0);
    CHECK(!RELEASE(100, 0, 0));
    CHECK(!PRESS(10000, 10, 10));
    CHECK(!PRESS(10015, 20, 10));
    CHECK(!RELEASE(10030, 20, 10));
    CHECK(STATE(25029) == STANDBY_ACTIVE);
    CHECK(STATE(25030) == STANDBY_LOOKING);
    /* Polls without a finger are not use. */
    CHECK(!RELEASE(60000, 20, 10));
    CHECK(STATE(70030) == STANDBY_CLOSING);
}

static void test_wake(uint32_t t)
{
    const uint32_t when[] = {15000, 60000, 62000}; /* eyes, closing, dark */
    const standby_state_t at_wake[] = {STANDBY_LOOKING, STANDBY_CLOSING, STANDBY_DARK};
    for (int i = 0; i < 3; ++i) {
        standby_t s;
        INIT(0);
        if (i == 2) UPDATE(60000);
        CHECK(STATE(when[i]) == at_wake[i]);
        CHECK(PRESS(when[i] + 10, 50, 50));
        CHECK(STATE(when[i] + 11) == STANDBY_ACTIVE);
        CHECK(PRESS(when[i] + 25, 90, 50));
        CHECK(RELEASE(when[i] + 40, 90, 50));
        CHECK(!RELEASE(when[i] + 55, 90, 50));
        CHECK(!PRESS(when[i] + 200, 50, 50));
        CHECK(!RELEASE(when[i] + 215, 50, 50));
    }
}

/* The interrupt wakes first and the press is read afterwards, or not at all. */
static void test_touch_wake(uint32_t t)
{
    standby_t s;
    INIT(0);
    TO_DARK(1000);
    standby_touch_wake(&s, t + 5000);
    CHECK(s.state == STANDBY_ACTIVE);
    CHECK(PRESS(5040, 50, 50));
    CHECK(PRESS(5060, 60, 50));
    CHECK(RELEASE(5080, 60, 50));
    CHECK(!PRESS(5100, 60, 50));
    CHECK(!RELEASE(5120, 60, 50));
    /* The touch was over before the read: the next one counts. */
    TO_DARK(10000);
    standby_touch_wake(&s, t + 15000);
    CHECK(!PRESS(15000 + STANDBY_SAME_TOUCH_MS, 50, 50));
    CHECK(!RELEASE(15400, 50, 50));
    /* The panel took long to wake, with the finger still down. */
    TO_DARK(20000);
    standby_touch_wake(&s, t + 25000);
    standby_shown(&s, t + 25400);
    CHECK(PRESS(25430, 50, 50));
    CHECK(RELEASE(25600, 50, 50));
    CHECK(!PRESS(25700, 50, 50));
}

/* A finger that rests on the glass, or a release that never arrived. */
static void test_still_finger(uint32_t t)
{
    standby_t s;
    INIT(0);
    CHECK(!PRESS(0, 50, 50));
    for (uint32_t at = 0; at <= 62000; at += 1000) {
        CHECK(!PRESS(at, 50, 50));
        UPDATE(at);
    }
    CHECK(s.state == STANDBY_DARK);
    /* The next real touch wakes the screen and is not passed on. */
    CHECK(PRESS(70000, 80, 50));
    CHECK(STATE(70001) == STANDBY_ACTIVE);
    CHECK(RELEASE(70020, 80, 50));
    CHECK(!PRESS(70100, 80, 50));
    CHECK(!RELEASE(70120, 80, 50));
    /* Lifting the finger wakes the screen too. */
    CHECK(!PRESS(80000, 50, 50));
    UPDATE(140000);
    CHECK(STATE(141000) == STANDBY_DARK);
    CHECK(!RELEASE(142000, 50, 50));
    CHECK(STATE(142001) == STANDBY_ACTIVE);
}

static void test_short_press(uint32_t t)
{
    standby_t s;
    INIT(0);
    CHECK(DOWN(1000) == STANDBY_NOTHING);
    CHECK(UPDATE(1100) == STANDBY_NOTHING);
    CHECK(UP(1200) == STANDBY_NOTHING);
    CHECK(STATE(1200 + STANDBY_DOUBLE_MS - 1) == STANDBY_ACTIVE);
    CHECK(STATE(1200 + STANDBY_DOUBLE_MS) == STANDBY_CLOSING);
    CHECK(STATE(1200 + STANDBY_DOUBLE_MS + EYES_CLOSING_MS) == STANDBY_DARK);
    /* Anything just under the switch-off time is still short. */
    INIT(0);
    DOWN(1000);
    CHECK(UPDATE(1000 + STANDBY_OFF_HOLD_MS - 1) == STANDBY_NOTHING);
    UP(1000 + STANDBY_OFF_HOLD_MS - 1);
    CHECK(STATE(1000 + STANDBY_OFF_HOLD_MS + STANDBY_DOUBLE_MS) == STANDBY_CLOSING);
}

static void test_long_press(uint32_t t)
{
    standby_t s;
    INIT(0);
    DOWN(1000);
    CHECK(UPDATE(1000 + STANDBY_OFF_HOLD_MS - 1) == STANDBY_NOTHING);
    CHECK(UPDATE(1000 + STANDBY_OFF_HOLD_MS) == STANDBY_POWER_OFF);
    CHECK(UPDATE(1000 + STANDBY_OFF_HOLD_MS + 100) == STANDBY_NOTHING);
    CHECK(UP(7000) == STANDBY_NOTHING);
    CHECK(STATE(8000) == STANDBY_ACTIVE);
    /* From a dark screen it wakes first and switches off all the same, also in an app that takes presses. */
    INIT(0);
    TO_DARK(1000);
    CHECK(standby_button(&s, t + 5000, true, true) == STANDBY_NOTHING);
    CHECK(s.state == STANDBY_ACTIVE);
    CHECK(CLAIMED(5000 + STANDBY_OFF_HOLD_MS) == STANDBY_POWER_OFF);
    /* A release read before the update that saw the time pass does nothing. */
    INIT(0);
    DOWN(1000);
    UP(1000 + STANDBY_OFF_HOLD_MS);
    CHECK(STATE(8000) == STANDBY_ACTIVE);
}

/* A press on a screen that is not fully on only wakes it. */
static void test_waking_press(uint32_t t)
{
    const uint32_t when[] = {15000, 60000, 62000}; /* eyes, closing, dark */
    for (int i = 0; i < 3; ++i) {
        standby_t s;
        INIT(0);
        if (i == 2) UPDATE(60000);
        UPDATE(when[i]);
        CHECK(s.state != STANDBY_ACTIVE);
        CHECK(DOWN(when[i] + 10) == STANDBY_NOTHING);
        CHECK(s.state == STANDBY_ACTIVE);
        CHECK(UP(when[i] + 100) == STANDBY_NOTHING);
        CHECK(STATE(when[i] + 1000) == STANDBY_ACTIVE);
        /* A second press right after it asks for the assistant. */
        INIT(0);
        if (i == 2) UPDATE(60000);
        UPDATE(when[i]);
        DOWN(when[i] + 10);
        UP(when[i] + 100);
        CHECK(DOWN(when[i] + 200) == STANDBY_ASSISTANT);
    }
}

static void test_double_press(uint32_t t)
{
    standby_t s;
    INIT(0);
    DOWN(1000);
    UP(1100);
    UPDATE(1300);
    CHECK(DOWN(1100 + STANDBY_DOUBLE_MS - 1) == STANDBY_ASSISTANT);
    CHECK(UP(1500) == STANDBY_NOTHING);
    CHECK(STATE(3000) == STANDBY_ACTIVE);
    /* Too late: standby began, and the press wakes. */
    INIT(0);
    DOWN(1000);
    UP(1100);
    UPDATE(1100 + STANDBY_DOUBLE_MS);
    CHECK(s.state == STANDBY_CLOSING);
    CHECK(DOWN(1500) == STANDBY_NOTHING);
    CHECK(s.state == STANDBY_ACTIVE);
    UP(1600);
    CHECK(STATE(3000) == STANDBY_ACTIVE);
    /* The same when no update ran in between. */
    INIT(0);
    DOWN(1000);
    UP(1100);
    CHECK(DOWN(1100 + STANDBY_DOUBLE_MS) == STANDBY_NOTHING);
    /* Holding the second press switches off. */
    INIT(0);
    DOWN(1000);
    UP(1100);
    CHECK(DOWN(1200) == STANDBY_ASSISTANT);
    CHECK(UPDATE(1200 + STANDBY_OFF_HOLD_MS) == STANDBY_POWER_OFF);
}

/* An app that takes short presses gets them at once: no standby, no assistant. */
static void test_claimed(uint32_t t)
{
    standby_t s;
    INIT(0);
    CHECK(standby_button(&s, t + 1000, true, true) == STANDBY_NOTHING);
    CHECK(standby_button(&s, t + 1100, false, true) == STANDBY_APP_PRESS);
    CHECK(standby_button(&s, t + 1200, true, true) == STANDBY_NOTHING);
    CHECK(standby_button(&s, t + 1300, false, true) == STANDBY_APP_PRESS);
    CHECK(CLAIMED(3000) == STANDBY_NOTHING);
    CHECK(s.state == STANDBY_ACTIVE);
    /* A waking press is not passed on. */
    CLAIMED(16300);
    CHECK(s.state == STANDBY_LOOKING);
    standby_button(&s, t + 16400, true, true);
    CHECK(standby_button(&s, t + 16500, false, true) == STANDBY_NOTHING);
}

/* The press that woke the board from off, or one held during the start. */
static void test_press_from_before_start(uint32_t t)
{
    standby_t s;
    standby_init(&s, t, true, true);
    CHECK(DOWN(10) == STANDBY_NOTHING);
    CHECK(UPDATE(10000) == STANDBY_NOTHING);
    CHECK(UP(11000) == STANDBY_NOTHING);
    CHECK(STATE(12000) == STANDBY_ACTIVE);
    DOWN(13000);
    UP(13100);
    CHECK(STATE(13100 + STANDBY_DOUBLE_MS) == STANDBY_CLOSING);
}

static void test_eyes(uint32_t t)
{
    standby_t s;
    INIT(0);
    MOVE(500); /* motion means nothing while the screen is on */
    CHECK(s.state == STANDBY_ACTIVE);
    TO_DARK(1000);
    MOVE(20000);
    CHECK(s.state == STANDBY_LOOKING);
    const uint32_t open = 20150;
    standby_shown(&s, t + open);
    CHECK(s.phase_ms == t + open);
    CHECK(STATE(open + STANDBY_LOOK_MS - 1) == STANDBY_LOOKING);
    CHECK(STATE(open + STANDBY_LOOK_MS) == STANDBY_CLOSING);
    CHECK(STATE(open + STANDBY_LOOK_MS + EYES_CLOSING_MS) == STANDBY_DARK);
    /* A touch or the button ends a showing, also while the eyes close. */
    const uint32_t shown[] = {50000, 50000 + EYES_OPENING_MS, 50000 + STANDBY_LOOK_MS};
    for (int i = 0; i < 3; ++i) {
        INIT(0);
        TO_DARK(1000);
        MOVE(50000);
        for (int j = 1; j <= i; ++j) UPDATE(shown[j]);
        CHECK(PRESS(shown[i] + 10, 50, 50));
        CHECK(s.state == STANDBY_ACTIVE);
        CHECK(RELEASE(shown[i] + 20, 50, 50));
        INIT(0);
        TO_DARK(1000);
        MOVE(50000);
        for (int j = 1; j <= i; ++j) UPDATE(shown[j]);
        CHECK(DOWN(shown[i] + 10) == STANDBY_NOTHING);
        UP(shown[i] + 100);
        CHECK(STATE(shown[i] + 1000) == STANDBY_ACTIVE);
    }
}

/* After an unanswered showing, continuous motion does not open the eyes again. */
static void test_quiet(uint32_t t)
{
    standby_t s;
    INIT(0);
    TO_DARK(1000);
    MOVE(20000);
    for (uint32_t at = 20100; at <= 33000; at += 100) {
        MOVE(at);
        UPDATE(at);
    }
    CHECK(s.state == STANDBY_DARK);
    MOVE(33000 + STANDBY_QUIET_MS - 1);
    CHECK(s.state == STANDBY_DARK);
    MOVE(33000 + 2 * STANDBY_QUIET_MS - 2);
    CHECK(s.state == STANDBY_DARK);
    MOVE(33000 + 3 * STANDBY_QUIET_MS - 2);
    CHECK(s.state == STANDBY_LOOKING);
    /* After an answered showing only the settling time counts: DARK from 66100 on. */
    PRESS(64000, 1, 1);
    RELEASE(64010, 1, 1);
    TO_DARK(65000);
    MOVE(66100 + STANDBY_SETTLE_MS - 1); /* still being put down */
    CHECK(s.state == STANDBY_DARK);
    MOVE(66100 + 2 * STANDBY_SETTLE_MS - 2);
    CHECK(s.state == STANDBY_DARK);
    MOVE(66100 + 3 * STANDBY_SETTLE_MS - 2);
    CHECK(s.state == STANDBY_LOOKING);
}

int main(void)
{
    static void (*const tests[])(uint32_t) = {
        test_times, test_minute, test_hold, test_touch, test_wake, test_touch_wake, test_still_finger,
        test_short_press, test_long_press, test_waking_press, test_double_press, test_claimed,
        test_press_from_before_start, test_eyes, test_quiet};
    for (size_t i = 0; i < sizeof(tests) / sizeof(tests[0]); ++i)
        for (size_t s = 0; s < START_COUNT; ++s) tests[i](STARTS[s]);
    puts("standby_rules: all tests passed");
    return 0;
}
