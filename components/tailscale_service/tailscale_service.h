/* Tailscale on MicroLink. One task owns the client: it runs while the switch is
 * on, Wi-Fi has an address and the board is not in standby. There is no auth
 * key: the user logs in once with the address that the snapshot carries. */
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "tailscale_rules.h"

#ifdef __cplusplus
extern "C" {
#endif

#define TAILSCALE_PEER_NAMES 5

typedef struct {
    char name[64];
    bool online;
} tailscale_peer_t;

typedef struct {
    bool enabled;
    tailscale_state_t state;
    char login_url[256]; /* with TAILSCALE_NEEDS_LOGIN; a credential until used, never log it */
    char address[16];    /* with TAILSCALE_CONNECTED */
    bool relay_down;     /* with TAILSCALE_CONNECTED: only direct connections may work */
    char device_name[48];
    int peer_count;      /* all of them; peers holds the first ones */
    tailscale_peer_t peers[TAILSCALE_PEER_NAMES];
} tailscale_snapshot_t;

/* Call after wifi_manager_init(). The other calls do nothing before it. */
bool tailscale_service_init(void);
/* Saved in NVS; off until the user switches it on. */
void tailscale_service_enable(bool enable);
void tailscale_service_set_standby(bool standby);
/* Switches it off and erases the keys. The device stays listed in the Tailscale console, and
 * the old keys can still be read from a copy of the flash until it is removed there. */
void tailscale_service_logout(void);
void tailscale_service_snapshot(tailscale_snapshot_t *out);
/* Before the radio is switched off: blocks until the client is stopped, at most
 * timeout_ms. It starts again once the Wi-Fi address has been gone. */
void tailscale_service_stop_for_shutdown(uint32_t timeout_ms);

#ifdef __cplusplus
}
#endif
