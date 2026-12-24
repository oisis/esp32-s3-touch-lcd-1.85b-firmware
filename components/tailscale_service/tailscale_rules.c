#include "tailscale_rules.h"

void tailscale_rules_hold(tailscale_rules_t *rules)
{
    rules->held = true;
}

/* Doubles from the first pause up to the maximum, counting in *count. */
static int64_t back_off(uint8_t *count)
{
    const int64_t pause = TAILSCALE_RETRY_FIRST_US << *count;
    if (pause >= TAILSCALE_RETRY_MAX_US) return TAILSCALE_RETRY_MAX_US;
    ++*count;
    return pause;
}

/* The relay has been down for so long that only a restart brings it back. */
static bool relay_stuck(tailscale_rules_t *rules, tailscale_relay_t relay, int64_t now_us)
{
    if (relay != TAILSCALE_RELAY_DOWN) {
        rules->relay_down = false;
        if (relay == TAILSCALE_RELAY_UP) rules->relay_restarts = 0;
        return false;
    }
    if (!rules->relay_down) {
        rules->relay_down = true;
        rules->relay_down_us = now_us;
    }
    uint8_t count = rules->relay_restarts;
    int64_t wait = back_off(&count);
    if (wait < TAILSCALE_RELAY_GRACE_US) wait = TAILSCALE_RELAY_GRACE_US;
    if (now_us - rules->relay_down_us < wait) return false;
    rules->relay_down = false;
    rules->relay_restarts = count;
    return true;
}

tailscale_action_t tailscale_rules_step(tailscale_rules_t *rules, const tailscale_conditions_t *now,
                                        tailscale_client_t client, bool logout, int64_t now_us)
{
    if (!now->has_ip) rules->held = false;
    /* Switching it on again tries at once. */
    if (!now->enabled) {
        rules->last_start = TAILSCALE_START_OK;
        rules->failures = 0;
        rules->retry_us = 0;
        rules->relay_restarts = 0;
    }
    const bool stuck = relay_stuck(rules, now->relay, now_us);
    const bool wanted = now->enabled && now->has_ip && !now->standby && !rules->held && !logout;
    const bool start = wanted && now_us >= rules->retry_us;

    switch (client) {
    case TAILSCALE_CLIENT_RUNNING:
        return wanted && !stuck ? TAILSCALE_DO_NOTHING : TAILSCALE_DO_STOP;
    case TAILSCALE_CLIENT_STOPPING:
        return TAILSCALE_DO_STOP;
    case TAILSCALE_CLIENT_STOPPED:
        if (logout || !now->enabled) return TAILSCALE_DO_DESTROY;
        break;
    case TAILSCALE_CLIENT_NONE:
        if (logout) return TAILSCALE_DO_ERASE;
        break;
    }
    return start ? TAILSCALE_DO_START : TAILSCALE_DO_NOTHING;
}

void tailscale_rules_started(tailscale_rules_t *rules, tailscale_start_t result, int64_t now_us)
{
    rules->last_start = result;
    if (result == TAILSCALE_START_OK) {
        rules->failures = 0;
        rules->retry_us = 0;
        return;
    }
    rules->retry_us = now_us + back_off(&rules->failures);
}

bool tailscale_rules_space(size_t available_entries, bool keys_stored)
{
    return keys_stored || available_entries >= TAILSCALE_NVS_ENTRIES;
}

bool tailscale_rules_memory(size_t free_bytes, size_t largest_block)
{
    return free_bytes >= TAILSCALE_RAM_FREE && largest_block >= TAILSCALE_RAM_BLOCK;
}

tailscale_state_t tailscale_rules_state(const tailscale_rules_t *rules, const tailscale_conditions_t *now,
                                        tailscale_client_t client, tailscale_link_t link, uint32_t address)
{
    if (client == TAILSCALE_CLIENT_STOPPING) return TAILSCALE_STOPPING;
    if (!now->enabled) return client == TAILSCALE_CLIENT_RUNNING ? TAILSCALE_STOPPING : TAILSCALE_OFF;
    if (client != TAILSCALE_CLIENT_RUNNING) {
        if (!now->has_ip) return TAILSCALE_WAITING_WIFI;
        if (rules->last_start == TAILSCALE_START_NO_SPACE) return TAILSCALE_NO_SPACE;
        if (rules->last_start == TAILSCALE_START_NO_MEMORY) return TAILSCALE_NO_MEMORY;
        if (rules->last_start == TAILSCALE_START_FAILED) return TAILSCALE_ERROR;
        return TAILSCALE_STARTING;
    }
    switch (link) {
    case TAILSCALE_LINK_NEEDS_LOGIN: return TAILSCALE_NEEDS_LOGIN;
    case TAILSCALE_LINK_CONNECTED: return address ? TAILSCALE_CONNECTED : TAILSCALE_STARTING;
    case TAILSCALE_LINK_REJECTED: return TAILSCALE_REJECTED;
    case TAILSCALE_LINK_CONNECTING: break;
    }
    return TAILSCALE_STARTING;
}
