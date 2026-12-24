/* Decisions of the Tailscale service that do not need ESP-IDF or MicroLink. */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    TAILSCALE_OFF,
    TAILSCALE_WAITING_WIFI,
    TAILSCALE_STARTING,
    TAILSCALE_NEEDS_LOGIN,
    TAILSCALE_CONNECTED,
    TAILSCALE_STOPPING,
    TAILSCALE_NO_SPACE,
    TAILSCALE_NO_MEMORY,
    TAILSCALE_REJECTED, /* the control server refused the device */
    TAILSCALE_ERROR,    /* the client did not start */
} tailscale_state_t;

/* The DERP relay of a connected client. */
typedef enum {
    TAILSCALE_RELAY_UNKNOWN, /* not connected */
    TAILSCALE_RELAY_UP,
    TAILSCALE_RELAY_DOWN,
} tailscale_relay_t;

typedef struct {
    bool enabled;
    bool has_ip;
    bool standby;
    tailscale_relay_t relay;
} tailscale_conditions_t;

typedef enum {
    TAILSCALE_CLIENT_NONE,
    TAILSCALE_CLIENT_STOPPED, /* initialised, keeps a pending login for the next start */
    TAILSCALE_CLIENT_RUNNING,
    TAILSCALE_CLIENT_STOPPING, /* a stop timed out and has to be repeated */
} tailscale_client_t;

typedef enum {
    TAILSCALE_DO_NOTHING,
    TAILSCALE_DO_START,
    TAILSCALE_DO_STOP,
    TAILSCALE_DO_DESTROY,
    TAILSCALE_DO_ERASE, /* the log out: keys and cached peers */
} tailscale_action_t;

typedef enum {
    TAILSCALE_START_OK,
    TAILSCALE_START_NO_SPACE,
    TAILSCALE_START_NO_MEMORY,
    TAILSCALE_START_FAILED,
} tailscale_start_t;

/* What the running client says about itself. */
typedef enum {
    TAILSCALE_LINK_CONNECTING,
    TAILSCALE_LINK_NEEDS_LOGIN,
    TAILSCALE_LINK_CONNECTED,
    TAILSCALE_LINK_REJECTED,
} tailscale_link_t;

#define TAILSCALE_RETRY_FIRST_US (60LL * 1000000)
#define TAILSCALE_RETRY_MAX_US (15 * 60LL * 1000000)

/* NVS entries (32 bytes each) that the keys and a full peer cache of 16 need:
 * 19 for the six keys, and twice 50 for the cache, which is rewritten before
 * the old copy goes. */
#define TAILSCALE_NVS_ENTRIES 130

/* Internal RAM for a start. MicroLink takes about 48 KB: four task stacks of
 * 8, 14, 12 and 8 KB, and some 5 KB of queues and task blocks. 20 KB stay free
 * for Wi-Fi, LVGL and audio. The largest block has to hold the 14 KB stack. */
#define TAILSCALE_RAM_FREE ((48 + 20) * 1024)
#define TAILSCALE_RAM_BLOCK (16 * 1024)

/* MicroLink gives the relay up after 3 attempts, which can take 3 minutes
 * with all their timeouts. No restart for it comes sooner. */
#define TAILSCALE_RELAY_GRACE_US (3 * 60LL * 1000000)

/* Zero it at boot. */
typedef struct {
    bool held; /* stopped before the radio goes off, until the address is gone */
    tailscale_start_t last_start;
    uint8_t failures;
    int64_t retry_us;
    bool relay_down;
    int64_t relay_down_us; /* since when */
    uint8_t relay_restarts;
} tailscale_rules_t;

/* Call before the radio is switched off. */
void tailscale_rules_hold(tailscale_rules_t *rules);
tailscale_action_t tailscale_rules_step(tailscale_rules_t *rules, const tailscale_conditions_t *now,
                                        tailscale_client_t client, bool logout, int64_t now_us);
/* A failed start is repeated after a pause that doubles up to the maximum. */
void tailscale_rules_started(tailscale_rules_t *rules, tailscale_start_t result, int64_t now_us);
bool tailscale_rules_space(size_t available_entries, bool keys_stored);
bool tailscale_rules_memory(size_t free_bytes, size_t largest_block);
/* Connected only with an address: MicroLink can report it without one. */
tailscale_state_t tailscale_rules_state(const tailscale_rules_t *rules, const tailscale_conditions_t *now,
                                        tailscale_client_t client, tailscale_link_t link, uint32_t address);

#ifdef __cplusplus
}
#endif
