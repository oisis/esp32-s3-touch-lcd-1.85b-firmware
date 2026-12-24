// Modified from the Waveshare factory application; see NOTICE.
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <time.h>
#include <sys/time.h>
#include "wifi_credentials.h"
#include "wifi_rules.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    bool ready;
    bool connected;
    bool connecting;
    bool radio_off; /* switched off: the network stayed away, or none is saved */
    bool credentials_saved; /* a network is stored in NVS */
    char ssid[33];
    char message[80];
    char saved_ssid[33];
    /* The last join the UI asked for; join_id tells it apart from older ones. */
    wifi_join_state_t join_state;
    wifi_join_error_t join_error;
    uint32_t join_id;
    char join_ssid[33];
    bool join_saved; /* with WIFI_JOIN_OK: the joined network was written to NVS */
} wifi_manager_snapshot_t;

/* Start after BSP init. Connects only with saved credentials; without a
 * connection the radio stops until a scan or a join is requested. */
bool wifi_manager_init(void);
void wifi_manager_get_snapshot(wifi_manager_snapshot_t *out);
bool wifi_manager_is_connected(void);
/* Called on the network worker before it switches the radio off; it may block
 * for a moment. One hook, for a service that closes its connections first. */
void wifi_manager_set_radio_stop_hook(void (*hook)(void));

typedef enum {
    WIFI_REQ_OK,
    WIFI_REQ_NOT_READY,
    WIFI_REQ_BUSY,
    WIFI_REQ_INVALID,
} wifi_request_t;
/* The network is saved only after it gave an IP address; a failed or cancelled
 * join returns to the saved one. The caller wipes its own copy of the password. */
wifi_request_t wifi_manager_join(const wifi_credentials_t *credentials, uint32_t *join_id);
void wifi_manager_cancel_join(void);
wifi_request_t wifi_manager_forget(void);
typedef enum {
    WIFI_CLOCK_UNSET,
    WIFI_CLOCK_RTC,
    WIFI_CLOCK_NETWORK,
    WIFI_CLOCK_COMPUTER,
} wifi_clock_source_t;
typedef struct {
    struct timeval instant;
    struct tm local;
    wifi_clock_source_t source;
} wifi_clock_snapshot_t;
/* Nonblocking local-time reads, safe on the GUI task. The network worker
 * seeds the system clock from the UTC RTC once and writes SNTP and computer
 * time back.
 * Validity survives a disconnect; neither getter performs I2C or Flash access. */
bool wifi_manager_get_clock(wifi_clock_snapshot_t *out);
bool wifi_manager_get_local_time(struct tm *out);
/* UTC time a computer sent; received_us is esp_timer_get_time() at its arrival.
 * The worker applies it unless SNTP already set the clock, and prints
 * "TIME OK" or "TIME NTP". */
void wifi_manager_set_computer_time(int64_t unix_ms, int64_t received_us);

/* Read-only survey, serialized by the same worker that owns connection changes.
 * Results never select a network or change saved credentials. */
typedef struct {
    uint32_t revision;
    bool running;
    int32_t error;
    size_t count;
    wifi_network_t networks[WIFI_NETWORK_LIMIT]; /* strongest first */
} wifi_scan_snapshot_t;
wifi_request_t wifi_manager_request_scan(void);
void wifi_manager_get_scan_snapshot(wifi_scan_snapshot_t *out);

#ifdef __cplusplus
}
#endif
