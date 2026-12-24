/* Decisions of the Wi-Fi worker that do not need ESP-IDF. */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    WIFI_JOIN_IDLE,
    WIFI_JOIN_CONNECTING,
    WIFI_JOIN_GETTING_IP,
    WIFI_JOIN_OK,
    WIFI_JOIN_FAILED,
} wifi_join_state_t;

typedef enum {
    WIFI_JOIN_ERR_NONE,
    WIFI_JOIN_ERR_PASSWORD,
    WIFI_JOIN_ERR_NOT_FOUND,
    WIFI_JOIN_ERR_SECURITY,
    WIFI_JOIN_ERR_NO_IP,
    WIFI_JOIN_ERR_TIMEOUT,
    WIFI_JOIN_ERR_OTHER,
} wifi_join_error_t;

/* Disconnects seen during one join attempt; zero it when the attempt starts. */
typedef struct {
    uint8_t password_failures;
    uint8_t not_found_failures;
} wifi_join_failures_t;

#define WIFI_ATTEMPTS 5
#define WIFI_ATTEMPT_US (12LL * 1000000)

/* Attempts at the saved network since it last gave an address; zero it to
 * start a fresh set. */
typedef struct {
    uint8_t started;
    int64_t next_us; /* end of the running attempt */
} wifi_attempts_t;

typedef enum {
    WIFI_RADIO_KEEP,
    WIFI_RADIO_CONNECT, /* start the next attempt */
    WIFI_RADIO_STOP,
} wifi_radio_step_t;

/* What the radio has to do now. Do not ask while a scan or a join uses it. */
wifi_radio_step_t wifi_rules_radio(wifi_attempts_t *attempts, bool saved_network,
                                   bool connected, int64_t now_us);

/* reason is wifi_event_sta_disconnected_t.reason. WIFI_JOIN_ERR_NONE means
 * that the attempt goes on; the time limit is the caller's job. */
wifi_join_error_t wifi_rules_disconnect(wifi_join_failures_t *failures, uint8_t reason);
/* The error of an attempt that ran out of time. had_failure: any disconnect or
 * driver error was seen. A password failure wins over "not found": it shows
 * that the network is there, and retyping the password is something to try. */
wifi_join_error_t wifi_rules_timeout(const wifi_join_failures_t *failures, bool had_failure);

#define WIFI_NETWORK_LIMIT 24

typedef struct {
    char ssid[33];
    int8_t rssi;
    bool open;
    bool supported;
    uint8_t channel;
    uint8_t auth_mode; /* wifi_auth_mode_t, kept as a number to stay free of ESP-IDF */
} wifi_network_t;

/* Adds one scan record to the list shown to the user, which stays sorted by
 * signal and unique by SSID and open/secured; a supported access point wins over
 * an unsupported one. Returns the new count. */
size_t wifi_rules_add_network(wifi_network_t list[WIFI_NETWORK_LIMIT], size_t count,
                              const wifi_network_t *record);

/* A network name that is safe to draw: valid UTF-8 is copied, and each control
 * character and each byte of an invalid sequence becomes '?'. Reads at most 32
 * bytes. For display only; joining needs the raw bytes. */
void wifi_rules_display_ssid(char out[33], const char *ssid);

#ifdef __cplusplus
}
#endif
