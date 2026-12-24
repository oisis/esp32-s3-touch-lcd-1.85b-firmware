#include "standby_rules.h"

void standby_init(standby_t *standby, uint32_t now_ms, bool eyes, bool button_down)
{
    *standby = (standby_t){.state = STANDBY_ACTIVE, .eyes = eyes, .used_ms = now_ms,
                           .motion_ms = now_ms, .stale = button_down};
}

void standby_used(standby_t *standby, uint32_t now_ms)
{
    standby->state = STANDBY_ACTIVE;
    standby->used_ms = now_ms;
    standby->from_motion = false;
    standby->pending_sleep = false;
}

static void start_closing(standby_t *standby, uint32_t now_ms)
{
    standby->state = STANDBY_CLOSING;
    standby->phase_ms = now_ms;
}

/* A short press that no second press followed puts the board into standby. */
static void end_double_press_time(standby_t *standby, uint32_t now_ms, bool claimed)
{
    if (!standby->pending || now_ms - standby->pending_ms < STANDBY_DOUBLE_MS) return;
    standby->pending = false;
    const bool on = standby->state == STANDBY_ACTIVE || standby->state == STANDBY_DIM;
    if (standby->pending_sleep && !claimed && on) start_closing(standby, now_ms);
}

standby_action_t standby_update(standby_t *standby, uint32_t now_ms, bool held, bool claimed)
{
    if (standby->down && !standby->off_sent && now_ms - standby->down_ms >= STANDBY_OFF_HOLD_MS) {
        standby->off_sent = true;
        return STANDBY_POWER_OFF;
    }
    end_double_press_time(standby, now_ms, claimed);
    switch (standby->state) {
    case STANDBY_ACTIVE:
    case STANDBY_DIM: {
        if (held) {
            standby->state = STANDBY_ACTIVE;
            standby->used_ms = now_ms;
            break;
        }
        const uint32_t unused_ms = now_ms - standby->used_ms;
        if (unused_ms >= STANDBY_AFTER_MS) start_closing(standby, now_ms);
        else if (unused_ms >= STANDBY_DIM_MS) standby->state = STANDBY_DIM;
        break;
    }
    case STANDBY_OPENING:
        if (now_ms - standby->phase_ms >= EYES_OPENING_MS) {
            standby->state = STANDBY_LOOKING;
            standby->phase_ms = now_ms;
        }
        break;
    case STANDBY_LOOKING:
        if (now_ms - standby->phase_ms >= STANDBY_LOOK_MS) start_closing(standby, now_ms);
        break;
    default:
        break;
    }
    const uint32_t closing_ms = standby->eyes ? EYES_CLOSING_MS : 0;
    if (standby->state == STANDBY_CLOSING && now_ms - standby->phase_ms >= closing_ms) {
        standby->state = STANDBY_DARK;
        standby->quiet_ms = standby->from_motion ? STANDBY_QUIET_MS : STANDBY_SETTLE_MS;
        if (!standby->from_motion) standby->motion_ms = now_ms;
        standby->from_motion = false;
    }
    return STANDBY_NOTHING;
}

static standby_action_t release_button(standby_t *standby, uint32_t now_ms, bool claimed)
{
    if (standby->stale) {
        standby->stale = false;
        return STANDBY_NOTHING;
    }
    if (!standby->down) return STANDBY_NOTHING;
    standby->down = false;
    if (standby->second || standby->off_sent || now_ms - standby->down_ms >= STANDBY_OFF_HOLD_MS) return STANDBY_NOTHING;
    if (claimed) return standby->wake_press ? STANDBY_NOTHING : STANDBY_APP_PRESS;
    standby->pending = true;
    standby->pending_sleep = !standby->wake_press;
    standby->pending_ms = now_ms;
    return STANDBY_NOTHING;
}

standby_action_t standby_button(standby_t *standby, uint32_t now_ms, bool pressed, bool claimed)
{
    if (!pressed) return release_button(standby, now_ms, claimed);
    if (standby->stale || standby->down) return STANDBY_NOTHING;
    end_double_press_time(standby, now_ms, claimed);
    const bool second = standby->pending && !claimed;
    standby->pending = false;
    standby->wake_press = standby->state != STANDBY_ACTIVE;
    standby_used(standby, now_ms);
    standby->down = true;
    standby->down_ms = now_ms;
    standby->second = second; /* holding it still switches off */
    standby->off_sent = false;
    return second ? STANDBY_ASSISTANT : STANDBY_NOTHING;
}

bool standby_touch(standby_t *standby, uint32_t now_ms, bool pressed, int x, int y)
{
    const bool began = pressed && !standby->touching;
    const bool moved = pressed && standby->touching && (x != standby->x || y != standby->y);
    const bool ended = !pressed && standby->touching;
    if (began) {
        standby->swallowing = standby->touch_woke && now_ms - standby->touch_woke_ms < STANDBY_SAME_TOUCH_MS;
        standby->touch_woke = false;
    }
    if ((began || moved) && standby->state != STANDBY_ACTIVE) standby->swallowing = true;
    const bool swallow = standby->swallowing;
    if (ended) standby->swallowing = false;
    standby->touching = pressed;
    standby->x = x;
    standby->y = y;
    if (began || moved || ended) standby_used(standby, now_ms);
    return swallow;
}

void standby_touch_wake(standby_t *standby, uint32_t now_ms)
{
    if (standby->state == STANDBY_ACTIVE) return;
    standby_used(standby, now_ms);
    standby->touch_woke = true;
    standby->touch_woke_ms = now_ms;
}

void standby_motion(standby_t *standby, uint32_t now_ms)
{
    const bool quiet = now_ms - standby->motion_ms >= standby->quiet_ms;
    standby->motion_ms = now_ms;
    if (standby->state != STANDBY_DARK || !standby->eyes || !quiet) return;
    standby->from_motion = true;
    standby->state = STANDBY_OPENING;
    standby->phase_ms = now_ms;
}

void standby_shown(standby_t *standby, uint32_t now_ms)
{
    if (standby->state == STANDBY_OPENING) standby->phase_ms = now_ms;
    /* No touch could be read while the panel woke. */
    if (standby->touch_woke) standby->touch_woke_ms = now_ms;
}

int standby_limit(standby_state_t state)
{
    switch (state) {
    case STANDBY_DARK: return 0;
    case STANDBY_DIM: return STANDBY_DIM_PERCENT;
    default: return 100;
    }
}
