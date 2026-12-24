#include "check.h"
#include "tailscale_rules.h"

#define MINUTE (60LL * 1000000)

static tailscale_rules_t rules;
static const tailscale_conditions_t ready = {.enabled = true, .has_ip = true};
static const tailscale_conditions_t off = {.has_ip = true};
static const tailscale_conditions_t no_wifi = {.enabled = true};
static const tailscale_conditions_t asleep = {.enabled = true, .has_ip = true, .standby = true};

static tailscale_action_t step(const tailscale_conditions_t *now, tailscale_client_t client, int64_t now_us)
{
    return tailscale_rules_step(&rules, now, client, false, now_us);
}

static void test_when_to_run(void)
{
    rules = (tailscale_rules_t){0};
    CHECK(step(&ready, TAILSCALE_CLIENT_NONE, 0) == TAILSCALE_DO_START);
    CHECK(step(&ready, TAILSCALE_CLIENT_STOPPED, 0) == TAILSCALE_DO_START);
    CHECK(step(&ready, TAILSCALE_CLIENT_RUNNING, 0) == TAILSCALE_DO_NOTHING);

    CHECK(step(&off, TAILSCALE_CLIENT_NONE, 0) == TAILSCALE_DO_NOTHING);
    CHECK(step(&off, TAILSCALE_CLIENT_RUNNING, 0) == TAILSCALE_DO_STOP);
    CHECK(step(&off, TAILSCALE_CLIENT_STOPPED, 0) == TAILSCALE_DO_DESTROY);

    /* A lost network and standby stop the client but keep it, with a pending login. */
    const tailscale_conditions_t *paused[] = {&no_wifi, &asleep};
    for (int i = 0; i < 2; ++i) {
        CHECK(step(paused[i], TAILSCALE_CLIENT_NONE, 0) == TAILSCALE_DO_NOTHING);
        CHECK(step(paused[i], TAILSCALE_CLIENT_RUNNING, 0) == TAILSCALE_DO_STOP);
        CHECK(step(paused[i], TAILSCALE_CLIENT_STOPPED, 0) == TAILSCALE_DO_NOTHING);
    }

    /* A stop that timed out is repeated, even if the client is wanted again. */
    CHECK(step(&ready, TAILSCALE_CLIENT_STOPPING, 0) == TAILSCALE_DO_STOP);
    CHECK(step(&off, TAILSCALE_CLIENT_STOPPING, 0) == TAILSCALE_DO_STOP);
}

static void test_logout(void)
{
    rules = (tailscale_rules_t){0};
    CHECK(tailscale_rules_step(&rules, &ready, TAILSCALE_CLIENT_RUNNING, true, 0) == TAILSCALE_DO_STOP);
    CHECK(tailscale_rules_step(&rules, &ready, TAILSCALE_CLIENT_STOPPING, true, 0) == TAILSCALE_DO_STOP);
    CHECK(tailscale_rules_step(&rules, &off, TAILSCALE_CLIENT_STOPPED, true, 0) == TAILSCALE_DO_DESTROY);
    CHECK(tailscale_rules_step(&rules, &off, TAILSCALE_CLIENT_NONE, true, 0) == TAILSCALE_DO_ERASE);
    CHECK(tailscale_rules_step(&rules, &ready, TAILSCALE_CLIENT_NONE, true, 0) == TAILSCALE_DO_ERASE);
}

static void test_hold(void)
{
    rules = (tailscale_rules_t){0};
    tailscale_rules_hold(&rules);
    CHECK(step(&ready, TAILSCALE_CLIENT_RUNNING, 0) == TAILSCALE_DO_STOP);
    CHECK(step(&ready, TAILSCALE_CLIENT_STOPPED, 0) == TAILSCALE_DO_NOTHING);
    CHECK(step(&no_wifi, TAILSCALE_CLIENT_STOPPED, 0) == TAILSCALE_DO_NOTHING);
    CHECK(step(&ready, TAILSCALE_CLIENT_STOPPED, 0) == TAILSCALE_DO_START);
}

static void test_back_off(void)
{
    rules = (tailscale_rules_t){0};
    int64_t now = 0;
    const int64_t pauses[] = {1, 2, 4, 8, 15, 15, 15};
    for (size_t i = 0; i < sizeof(pauses) / sizeof(pauses[0]); ++i) {
        tailscale_rules_started(&rules, TAILSCALE_START_FAILED, now);
        CHECK(step(&ready, TAILSCALE_CLIENT_NONE, now + pauses[i] * MINUTE - 1) == TAILSCALE_DO_NOTHING);
        now += pauses[i] * MINUTE;
        CHECK(step(&ready, TAILSCALE_CLIENT_NONE, now) == TAILSCALE_DO_START);
    }
    /* Off and on again tries at once, and the pauses start over. */
    tailscale_rules_started(&rules, TAILSCALE_START_NO_SPACE, now);
    CHECK(step(&off, TAILSCALE_CLIENT_NONE, now) == TAILSCALE_DO_NOTHING);
    CHECK(step(&ready, TAILSCALE_CLIENT_NONE, now) == TAILSCALE_DO_START);
    tailscale_rules_started(&rules, TAILSCALE_START_FAILED, now);
    CHECK(step(&ready, TAILSCALE_CLIENT_NONE, now + MINUTE) == TAILSCALE_DO_START);
    tailscale_rules_started(&rules, TAILSCALE_START_OK, now);
    CHECK(step(&ready, TAILSCALE_CLIENT_STOPPED, now) == TAILSCALE_DO_START);
}

static void test_space(void)
{
    CHECK(!tailscale_rules_space(0, false));
    CHECK(!tailscale_rules_space(TAILSCALE_NVS_ENTRIES - 1, false));
    CHECK(tailscale_rules_space(TAILSCALE_NVS_ENTRIES, false));
    CHECK(tailscale_rules_space(0, true)); /* the keys already have their room */
}

static void test_memory(void)
{
    CHECK(!tailscale_rules_memory(0, 0));
    CHECK(!tailscale_rules_memory(TAILSCALE_RAM_FREE - 1, TAILSCALE_RAM_BLOCK));
    CHECK(!tailscale_rules_memory(TAILSCALE_RAM_FREE, TAILSCALE_RAM_BLOCK - 1));
    CHECK(tailscale_rules_memory(TAILSCALE_RAM_FREE, TAILSCALE_RAM_BLOCK));
}

static const tailscale_conditions_t relay_up = {.enabled = true, .has_ip = true, .relay = TAILSCALE_RELAY_UP};
static const tailscale_conditions_t relay_down = {.enabled = true, .has_ip = true, .relay = TAILSCALE_RELAY_DOWN};

/* The relay goes down at *now: the restart comes after exactly the given minutes. */
static void check_relay_restart(int64_t *now, int minutes)
{
    CHECK(step(&relay_down, TAILSCALE_CLIENT_RUNNING, *now) == TAILSCALE_DO_NOTHING);
    CHECK(step(&relay_down, TAILSCALE_CLIENT_RUNNING, *now + minutes * MINUTE - 1) == TAILSCALE_DO_NOTHING);
    *now += minutes * MINUTE;
    CHECK(step(&relay_down, TAILSCALE_CLIENT_RUNNING, *now) == TAILSCALE_DO_STOP);
    /* The client starts again, and is not connected for a while. */
    CHECK(step(&ready, TAILSCALE_CLIENT_STOPPED, *now) == TAILSCALE_DO_START);
    CHECK(step(&ready, TAILSCALE_CLIENT_RUNNING, *now) == TAILSCALE_DO_NOTHING);
}

static void test_relay(void)
{
    rules = (tailscale_rules_t){0};
    int64_t now = 0; /* time 0 is a valid start */
    const int minutes[] = {3, 3, 4, 8, 15, 15};
    for (size_t i = 0; i < sizeof(minutes) / sizeof(minutes[0]); ++i) check_relay_restart(&now, minutes[i]);

    /* A relay that comes back starts the pauses over. */
    CHECK(step(&relay_up, TAILSCALE_CLIENT_RUNNING, now) == TAILSCALE_DO_NOTHING);
    check_relay_restart(&now, 3);

    /* A short outage does not add up with the next one. */
    CHECK(step(&relay_down, TAILSCALE_CLIENT_RUNNING, now) == TAILSCALE_DO_NOTHING);
    CHECK(step(&relay_up, TAILSCALE_CLIENT_RUNNING, now + 2 * MINUTE) == TAILSCALE_DO_NOTHING);
    now += 3 * MINUTE;
    check_relay_restart(&now, 3);
}

static tailscale_state_t state(const tailscale_conditions_t *now, tailscale_client_t client,
                               tailscale_link_t link, uint32_t address)
{
    return tailscale_rules_state(&rules, now, client, link, address);
}

static void test_state(void)
{
    rules = (tailscale_rules_t){0};
    const tailscale_client_t running = TAILSCALE_CLIENT_RUNNING;
    CHECK(state(&off, TAILSCALE_CLIENT_NONE, TAILSCALE_LINK_CONNECTING, 0) == TAILSCALE_OFF);
    CHECK(state(&off, running, TAILSCALE_LINK_CONNECTED, 1) == TAILSCALE_STOPPING);
    CHECK(state(&ready, TAILSCALE_CLIENT_STOPPING, TAILSCALE_LINK_CONNECTING, 0) == TAILSCALE_STOPPING);
    CHECK(state(&no_wifi, TAILSCALE_CLIENT_STOPPED, TAILSCALE_LINK_CONNECTING, 0) == TAILSCALE_WAITING_WIFI);
    CHECK(state(&ready, TAILSCALE_CLIENT_NONE, TAILSCALE_LINK_CONNECTING, 0) == TAILSCALE_STARTING);
    CHECK(state(&ready, running, TAILSCALE_LINK_CONNECTING, 0) == TAILSCALE_STARTING);
    CHECK(state(&ready, running, TAILSCALE_LINK_NEEDS_LOGIN, 0) == TAILSCALE_NEEDS_LOGIN);
    CHECK(state(&ready, running, TAILSCALE_LINK_CONNECTED, 0) == TAILSCALE_STARTING);
    CHECK(state(&ready, running, TAILSCALE_LINK_CONNECTED, 0x64000001) == TAILSCALE_CONNECTED);
    CHECK(state(&ready, running, TAILSCALE_LINK_REJECTED, 0) == TAILSCALE_REJECTED);

    tailscale_rules_started(&rules, TAILSCALE_START_NO_SPACE, 0);
    CHECK(state(&ready, TAILSCALE_CLIENT_NONE, TAILSCALE_LINK_CONNECTING, 0) == TAILSCALE_NO_SPACE);
    tailscale_rules_started(&rules, TAILSCALE_START_NO_MEMORY, 0);
    CHECK(state(&ready, TAILSCALE_CLIENT_STOPPED, TAILSCALE_LINK_CONNECTING, 0) == TAILSCALE_NO_MEMORY);
    tailscale_rules_started(&rules, TAILSCALE_START_FAILED, 0);
    CHECK(state(&ready, TAILSCALE_CLIENT_NONE, TAILSCALE_LINK_CONNECTING, 0) == TAILSCALE_ERROR);
}

int main(void)
{
    test_when_to_run();
    test_logout();
    test_hold();
    test_back_off();
    test_space();
    test_memory();
    test_relay();
    test_state();
    puts("tailscale_rules: OK");
    return 0;
}
