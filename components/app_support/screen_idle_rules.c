#include "screen_idle_rules.h"

void screen_idle_init(screen_idle_t *idle, uint32_t now_ms)
{
    *idle = (screen_idle_t){.state = SCREEN_IDLE_ACTIVE, .used_ms = now_ms};
}

void screen_idle_used(screen_idle_t *idle, uint32_t now_ms)
{
    idle->state = SCREEN_IDLE_ACTIVE;
    idle->used_ms = now_ms;
}

screen_idle_state_t screen_idle_update(screen_idle_t *idle, uint32_t now_ms, bool held)
{
    if (held) {
        screen_idle_used(idle, now_ms);
        return idle->state;
    }
    /* A dark screen stays dark until it is used, also after the clock has wrapped around. */
    if (idle->state == SCREEN_IDLE_OFF) return idle->state;
    const uint32_t unused_ms = now_ms - idle->used_ms;
    if (unused_ms >= SCREEN_IDLE_OFF_MS) idle->state = SCREEN_IDLE_OFF;
    else if (unused_ms >= SCREEN_IDLE_DIM_MS) idle->state = SCREEN_IDLE_DIM;
    return idle->state;
}

bool screen_idle_touch(screen_idle_t *idle, uint32_t now_ms, bool pressed, int x, int y)
{
    const bool began = pressed && !idle->touching;
    const bool moved = pressed && idle->touching && (x != idle->x || y != idle->y);
    const bool ended = !pressed && idle->touching;
    if (began) idle->swallowing = false;
    if ((began || moved) && idle->state != SCREEN_IDLE_ACTIVE) idle->swallowing = true;
    const bool swallow = idle->swallowing;
    if (ended) idle->swallowing = false;
    idle->touching = pressed;
    idle->x = x;
    idle->y = y;
    if (began || moved || ended) screen_idle_used(idle, now_ms);
    return swallow;
}

int screen_idle_limit(screen_idle_state_t state)
{
    switch (state) {
    case SCREEN_IDLE_OFF: return 0;
    case SCREEN_IDLE_DIM: return SCREEN_IDLE_DIM_PERCENT;
    default: return 100;
    }
}
