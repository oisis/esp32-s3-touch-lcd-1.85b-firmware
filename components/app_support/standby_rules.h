/* What the screen and the BOOT button do: dimming, standby with its eyes, which touch or press
 * only wakes, and what a press means. Plain C without ESP-IDF.
 * Times are milliseconds of a free-running clock that may wrap around. */
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "eyes.h"

#ifdef __cplusplus
extern "C" {
#endif

#define STANDBY_DIM_MS (30 * 1000)
#define STANDBY_AFTER_MS (60 * 1000) /* counted from the last use, not from the dimming */
#define STANDBY_DIM_PERCENT 10
#define STANDBY_LOOK_MS (10 * 1000)   /* open eyes nobody answers */
/* Time without motion before motion counts: */
#define STANDBY_SETTLE_MS (2 * 1000)  /* in a new standby: the board is still being put down */
#define STANDBY_QUIET_MS (10 * 1000)  /* after eyes nobody answered: a board in a pocket */
#define STANDBY_OFF_HOLD_MS (5 * 1000)
#define STANDBY_DOUBLE_MS 300         /* from a release to the second press */
#define STANDBY_SAME_TOUCH_MS 300     /* a press read this soon after a wake is the waking touch */

typedef enum {
    STANDBY_ACTIVE,
    STANDBY_DIM,
    STANDBY_CLOSING, /* the eyes close; standby follows */
    STANDBY_DARK,
    STANDBY_OPENING, /* the board was moved in standby */
    STANDBY_LOOKING,
} standby_state_t;

typedef enum {
    STANDBY_NOTHING,
    STANDBY_APP_PRESS, /* a short press for the app that takes them */
    STANDBY_ASSISTANT, /* a double press */
    STANDBY_POWER_OFF, /* the button has been held long enough */
} standby_action_t;

/* One owner; no locking. */
typedef struct {
    standby_state_t state;
    bool eyes;          /* without them standby starts at once and motion does not count */
    uint32_t used_ms;   /* the last use */
    uint32_t phase_ms;  /* the start of CLOSING, OPENING or LOOKING */
    uint32_t motion_ms; /* the last motion */
    bool from_motion;   /* the eyes show because the board was moved */
    uint32_t quiet_ms;  /* the time without motion that is needed now */

    bool touching;
    bool swallowing; /* this touch woke the screen, so no control may see it */
    bool touch_woke; /* woken by the touch interrupt, its press not read yet */
    uint32_t touch_woke_ms;
    int x, y;

    bool down;          /* the button */
    bool stale;         /* pressed since before the start: ignored until released */
    bool wake_press;    /* this press woke the screen */
    bool second;        /* the second of a double press: its release does nothing */
    bool off_sent;      /* this press has switched off */
    bool pending;       /* released, a second press may follow */
    bool pending_sleep; /* without it, standby starts */
    uint32_t down_ms, pending_ms;
} standby_t;

void standby_init(standby_t *standby, uint32_t now_ms, bool eyes, bool button_down);

/* Someone uses the board: wakes to the last view and starts the time again. */
void standby_used(standby_t *standby, uint32_t now_ms);

/* Call regularly. While held the screen does not dim or go to standby by itself, and the full time
 * starts when the hold ends. claimed: the app in front takes short presses. */
standby_action_t standby_update(standby_t *standby, uint32_t now_ms, bool held, bool claimed);

/* A debounced edge of the button. Repeated edges of the same kind are ignored. */
standby_action_t standby_button(standby_t *standby, uint32_t now_ms, bool pressed, bool claimed);

/* One touch sample. True if no control may see it: a touch on a screen that is not fully on only
 * wakes it, up to and including the release. A finger that does not move is not use, so a lost
 * release cannot keep the screen on. */
bool standby_touch(standby_t *standby, uint32_t now_ms, bool pressed, int x, int y);

/* The touch interrupt woke the chip; the touch may be over before it can be read. */
void standby_touch_wake(standby_t *standby, uint32_t now_ms);

/* The motion sensor saw the board move. */
void standby_motion(standby_t *standby, uint32_t now_ms);

/* The panel is awake again: the opening of the eyes, or the time for the waking touch, starts now. */
void standby_shown(standby_t *standby, uint32_t now_ms);

/* The highest brightness the backlight may have, in percent. */
int standby_limit(standby_state_t state);

#ifdef __cplusplus
}
#endif
