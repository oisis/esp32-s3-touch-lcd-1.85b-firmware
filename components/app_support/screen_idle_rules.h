/* When the screen dims and goes dark, and which touch only wakes it. Plain C without ESP-IDF.
 * Times are milliseconds of a free-running clock that may wrap around. */
#pragma once
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define SCREEN_IDLE_DIM_MS (30 * 1000)
#define SCREEN_IDLE_OFF_MS (60 * 1000) /* counted from the last use, not from the dimming */
#define SCREEN_IDLE_DIM_PERCENT 10

typedef enum { SCREEN_IDLE_ACTIVE, SCREEN_IDLE_DIM, SCREEN_IDLE_OFF } screen_idle_state_t;

/* One owner; no locking. */
typedef struct {
    screen_idle_state_t state;
    uint32_t used_ms;  /* the last use */
    bool touching;
    bool swallowing;   /* this touch woke the screen, so no control may see it */
    int x, y;
} screen_idle_t;

void screen_idle_init(screen_idle_t *idle, uint32_t now_ms);

/* Someone uses the board: wakes the screen and starts the time again. */
void screen_idle_used(screen_idle_t *idle, uint32_t now_ms);

/* Call regularly. While held the screen stays on, and the full time starts when the hold ends. */
screen_idle_state_t screen_idle_update(screen_idle_t *idle, uint32_t now_ms, bool held);

/* One touch sample. True if no control may see it: a touch on a dimmed or dark screen only wakes
 * it, up to and including the release. A finger that does not move is not use, so a lost release
 * cannot keep the screen on. */
bool screen_idle_touch(screen_idle_t *idle, uint32_t now_ms, bool pressed, int x, int y);

/* The highest brightness the backlight may have, in percent. */
int screen_idle_limit(screen_idle_state_t state);

#ifdef __cplusplus
}
#endif
