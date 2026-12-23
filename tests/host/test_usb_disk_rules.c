#include <stdint.h>
#include "check.h"
#include "usb_disk_rules.h"

static const usb_disk_link_t NOBODY = {0};
static const usb_disk_link_t NOBODY_ASLEEP = {.suspended = true};
static const usb_disk_link_t USING = {.attached = true};
static const usb_disk_link_t ASLEEP = {.attached = true, .suspended = true};
static const usb_disk_link_t EJECTED = {.attached = true, .ejected = true};
static const usb_disk_link_t EJECTED_DETACHED = {.ejected = true};

/* Start times of every scenario: time 0, an ordinary one, ones that wrap during a timer and
 * ones that make a timer start exactly at time 0 (-100: eject and suspend, -4000: lost cable). */
static const uint32_t STARTS[] = {0, 5000, UINT32_MAX - 150000, UINT32_MAX - 60000, UINT32_MAX - 5000,
                                  UINT32_MAX - 3999, UINT32_MAX - 1500, UINT32_MAX - 500, UINT32_MAX - 99,
                                  UINT32_MAX};
#define START_COUNT (sizeof(STARTS) / sizeof(STARTS[0]))

#define LEAVES(link, at) (usb_disk_leave_update(&leave, link, t + (at)) == USB_DISK_LEAVE)
#define STATUS(link, at) usb_disk_leave_update(&leave, link, t + (at))
#define TAP(at) usb_disk_leave_button(&leave, t + (at))
#define ASKING(at) usb_disk_leave_asking(&leave, t + (at))
#define OFFER(connected, card, at) usb_disk_prompt_update(&prompt, connected, card, t + (at))

static void test_status(uint32_t t)
{
    usb_disk_leave_t leave;
    usb_disk_leave_init(&leave, t);
    CHECK(STATUS(NOBODY, 0) == USB_DISK_WAITING);
    CHECK(STATUS(USING, 100) == USB_DISK_ACTIVE);
    CHECK(STATUS(ASLEEP, 200) == USB_DISK_WAITING);
    CHECK(STATUS(EJECTED, 300) == USB_DISK_WAITING);
}

/* An eject or a detach leaves after 2 s. */
static void test_let_go(uint32_t t)
{
    const usb_disk_link_t gone[] = {EJECTED, NOBODY, EJECTED_DETACHED};
    for (int i = 0; i < 3; ++i) {
        usb_disk_leave_t leave;
        usb_disk_leave_init(&leave, t);
        CHECK(!LEAVES(USING, 0));
        CHECK(!LEAVES(gone[i], 100));
        CHECK(!LEAVES(gone[i], 2099));
        CHECK(LEAVES(gone[i], 2100));
    }

    /* A detach right after the eject does not restart the timer. */
    usb_disk_leave_t leave;
    usb_disk_leave_init(&leave, t);
    CHECK(!LEAVES(USING, 0));
    CHECK(!LEAVES(EJECTED, 100));
    CHECK(!LEAVES(EJECTED_DETACHED, 1000));
    CHECK(LEAVES(EJECTED_DETACHED, 2100));
}

/* A load or a new attach cancels, and the next eject gets the full 2 s. */
static void test_let_go_cancelled(uint32_t t)
{
    const usb_disk_link_t gone[] = {EJECTED, NOBODY};
    for (int i = 0; i < 2; ++i) {
        usb_disk_leave_t leave;
        usb_disk_leave_init(&leave, t);
        CHECK(!LEAVES(USING, 0));
        CHECK(!LEAVES(gone[i], 100));
        CHECK(STATUS(USING, 2099) == USB_DISK_ACTIVE);
        CHECK(STATUS(USING, 60000) == USB_DISK_ACTIVE);
        CHECK(!LEAVES(gone[i], 60100));
        CHECK(!LEAVES(gone[i], 62099));
        CHECK(LEAVES(gone[i], 62100));
    }
}

static void test_suspend(uint32_t t)
{
    usb_disk_leave_t leave;
    usb_disk_leave_init(&leave, t);
    CHECK(!LEAVES(USING, 0));
    CHECK(!LEAVES(ASLEEP, 100));
    CHECK(!LEAVES(ASLEEP, 10099));
    CHECK(LEAVES(ASLEEP, 10100));

    /* A resume cancels; 10 s must be continuous. */
    usb_disk_leave_init(&leave, t);
    CHECK(!LEAVES(USING, 0));
    CHECK(!LEAVES(ASLEEP, 100));
    CHECK(!LEAVES(USING, 10099));
    CHECK(!LEAVES(ASLEEP, 10200));
    CHECK(!LEAVES(ASLEEP, 20199));
    CHECK(LEAVES(ASLEEP, 20200));
}

static void test_nobody_came(uint32_t t)
{
    const usb_disk_link_t idle[] = {NOBODY, NOBODY_ASLEEP};
    for (int i = 0; i < 2; ++i) {
        usb_disk_leave_t leave;
        usb_disk_leave_init(&leave, t);
        for (uint32_t at = 0; at < 120000; at += 200) CHECK(!LEAVES(idle[i], at));
        CHECK(!LEAVES(idle[i], 119999));
        CHECK(LEAVES(idle[i], 120000));
    }

    /* A computer that came just in time stops this timer. */
    usb_disk_leave_t leave;
    usb_disk_leave_init(&leave, t);
    CHECK(!LEAVES(NOBODY, 0));
    CHECK(!LEAVES(USING, 119999));
    CHECK(!LEAVES(USING, 120000));
}

static void test_long_use(uint32_t t)
{
    usb_disk_leave_t leave;
    usb_disk_leave_init(&leave, t);
    for (uint32_t at = 0; at <= 3600000; at += 200) CHECK(STATUS(USING, at) == USB_DISK_ACTIVE);
}

static void test_button_in_use(uint32_t t)
{
    usb_disk_leave_t leave;
    usb_disk_leave_init(&leave, t);
    CHECK(!LEAVES(USING, 0));
    CHECK(!ASKING(0));
    CHECK(!TAP(0));
    CHECK(ASKING(0));
    CHECK(!LEAVES(USING, 9999));
    CHECK(ASKING(9999));
    CHECK(TAP(9999));

    usb_disk_leave_init(&leave, t);
    CHECK(!LEAVES(USING, 0));
    CHECK(!TAP(100));
    CHECK(!LEAVES(USING, 10100));
    CHECK(!ASKING(10100));
    CHECK(!TAP(10100)); /* too late: asks again */
    CHECK(ASKING(10100));
    CHECK(TAP(10200));
}

static void test_button_not_in_use(uint32_t t)
{
    const usb_disk_link_t free_card[] = {NOBODY, NOBODY_ASLEEP, ASLEEP, EJECTED, EJECTED_DETACHED};
    usb_disk_leave_t leave;
    usb_disk_leave_init(&leave, t);
    CHECK(!ASKING(0));
    CHECK(TAP(0)); /* before the first update */
    for (int i = 0; i < 5; ++i) {
        usb_disk_leave_init(&leave, t);
        CHECK(!LEAVES(free_card[i], 100));
        CHECK(!ASKING(100));
        CHECK(TAP(100));
    }

    /* The question goes away when the computer lets the card go. */
    usb_disk_leave_init(&leave, t);
    CHECK(!LEAVES(USING, 0));
    CHECK(!TAP(100));
    CHECK(!LEAVES(EJECTED, 200));
    CHECK(!ASKING(200));
    CHECK(TAP(200));
}

static void test_prompt_delay(uint32_t t)
{
    usb_disk_prompt_t prompt;
    usb_disk_prompt_init(&prompt, true, t);
    CHECK(!OFFER(true, true, 0));
    CHECK(!OFFER(true, true, 2999));
    CHECK(OFFER(true, true, 3000));
    CHECK(OFFER(true, true, 600000));

    /* Without a connection nothing is offered; the delay starts with the connection. */
    usb_disk_prompt_init(&prompt, false, t);
    CHECK(!OFFER(false, true, 0));
    CHECK(!OFFER(false, true, 10000));
    CHECK(!OFFER(true, true, 10500));
    CHECK(!OFFER(true, true, 13499));
    CHECK(OFFER(true, true, 13500));
}

static void test_prompt_at_start(uint32_t t)
{
    usb_disk_prompt_t prompt;
    usb_disk_prompt_init(&prompt, false, t);
    CHECK(!OFFER(true, true, 0));
    CHECK(!OFFER(true, true, 3000));
    CHECK(!OFFER(true, true, 600000));
    CHECK(!OFFER(false, true, 600100));
    CHECK(!OFFER(true, true, 601100));
    CHECK(OFFER(true, true, 604100));

    /* After a restart the computer may need a few seconds to find the board: still the old connection. */
    usb_disk_prompt_init(&prompt, false, t);
    CHECK(!OFFER(true, true, 0));
    CHECK(!OFFER(false, true, 500));
    CHECK(!OFFER(true, true, 5000));
    CHECK(!OFFER(true, true, 600000));

    /* Switched on without a cable: a computer connected soon after counts. */
    usb_disk_prompt_init(&prompt, true, t);
    CHECK(!OFFER(false, true, 0));
    CHECK(!OFFER(true, true, 2000));
    CHECK(OFFER(true, true, 5000));
}

static void test_prompt_card(uint32_t t)
{
    usb_disk_prompt_t prompt;
    usb_disk_prompt_init(&prompt, true, t);
    for (uint32_t at = 0; at <= 60000; at += 500) CHECK(!OFFER(true, false, at)); /* busy or no card */
    CHECK(OFFER(true, true, 60500));
    CHECK(!OFFER(true, false, 61000));
    CHECK(OFFER(true, true, 61500));
}

static void test_prompt_lost(uint32_t t)
{
    usb_disk_prompt_t prompt;
    usb_disk_prompt_init(&prompt, true, t);
    CHECK(!OFFER(true, true, 0));
    CHECK(OFFER(true, true, 3000));
    CHECK(!OFFER(false, true, 4000)); /* hidden at once */
    CHECK(!OFFER(false, true, 4999));
    CHECK(OFFER(true, true, 4999)); /* same connection: no new delay */
    CHECK(!OFFER(false, true, 6000));
    CHECK(!OFFER(true, true, 7000)); /* 1 s: a new connection */
    CHECK(!OFFER(true, true, 9999));
    CHECK(OFFER(true, true, 10000));
}

static void test_prompt_dismiss(uint32_t t)
{
    usb_disk_prompt_t prompt;
    usb_disk_prompt_init(&prompt, true, t);
    CHECK(!OFFER(true, true, 0));
    CHECK(OFFER(true, true, 3000));
    usb_disk_prompt_dismiss(&prompt);
    CHECK(!OFFER(true, true, 3000));
    CHECK(!OFFER(true, true, 600000));
    CHECK(!OFFER(false, true, 600100));
    CHECK(!OFFER(true, true, 601099)); /* dropout under 1 s: still quiet */
    CHECK(!OFFER(true, true, 610000));
    CHECK(!OFFER(false, true, 611000));
    CHECK(!OFFER(false, true, 613000));
    CHECK(!OFFER(true, true, 614000));
    CHECK(OFFER(true, true, 617000));
}

int main(void)
{
    void (*const tests[])(uint32_t) = {
        test_status,        test_let_go,          test_let_go_cancelled, test_suspend,
        test_nobody_came,   test_long_use,        test_button_in_use,    test_button_not_in_use,
        test_prompt_delay,  test_prompt_at_start, test_prompt_card,      test_prompt_lost,
        test_prompt_dismiss,
    };
    for (size_t i = 0; i < sizeof(tests) / sizeof(tests[0]); ++i) {
        for (size_t s = 0; s < START_COUNT; ++s) tests[i](STARTS[s]);
    }
    puts("usb_disk_rules: all tests passed");
    return 0;
}
