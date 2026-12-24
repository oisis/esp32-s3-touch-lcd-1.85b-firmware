#include "wifi_rules.h"
#include <string.h>

#define FAILURES_TO_GIVE_UP 2

static bool failed_twice(uint8_t *failures)
{
    if (*failures < FAILURES_TO_GIVE_UP) ++*failures;
    return *failures == FAILURES_TO_GIVE_UP;
}

wifi_join_error_t wifi_rules_disconnect(wifi_join_failures_t *failures, uint8_t reason)
{
    switch (reason) {
    case 14:  /* MIC failure */
    case 15:  /* 4-way handshake timeout */
    case 202: /* authentication failed */
    case 204: /* handshake timeout */
        return failed_twice(&failures->password_failures) ? WIFI_JOIN_ERR_PASSWORD : WIFI_JOIN_ERR_NONE;
    case 201: /* no AP found */
        return failed_twice(&failures->not_found_failures) ? WIFI_JOIN_ERR_NOT_FOUND : WIFI_JOIN_ERR_NONE;
    case 210: /* no AP with compatible security */
    case 211: /* no AP within the authmode threshold */
        return WIFI_JOIN_ERR_SECURITY;
    default: /* including 8, our own disconnect */
        return WIFI_JOIN_ERR_NONE;
    }
}

wifi_join_error_t wifi_rules_timeout(const wifi_join_failures_t *failures, bool had_failure)
{
    if (failures->password_failures) return WIFI_JOIN_ERR_PASSWORD;
    if (failures->not_found_failures) return WIFI_JOIN_ERR_NOT_FOUND;
    return had_failure ? WIFI_JOIN_ERR_OTHER : WIFI_JOIN_ERR_TIMEOUT;
}

wifi_radio_step_t wifi_rules_radio(wifi_attempts_t *attempts, bool saved_network,
                                   bool connected, int64_t now_us)
{
    if (connected) {
        *attempts = (wifi_attempts_t){0};
        return WIFI_RADIO_KEEP;
    }
    if (!saved_network) return WIFI_RADIO_STOP;
    if (attempts->started && now_us < attempts->next_us) return WIFI_RADIO_KEEP;
    if (attempts->started == WIFI_ATTEMPTS) return WIFI_RADIO_STOP;
    ++attempts->started;
    attempts->next_us = now_us + WIFI_ATTEMPT_US;
    return WIFI_RADIO_CONNECT;
}

static void remove_at(wifi_network_t *list, size_t count, size_t index)
{
    memmove(&list[index], &list[index + 1], (count - index - 1) * sizeof(*list));
}

size_t wifi_rules_add_network(wifi_network_t list[WIFI_NETWORK_LIMIT], size_t count,
                              const wifi_network_t *record)
{
    if (!record->ssid[0]) return count;

    for (size_t i = 0; i < count; ++i) {
        if (list[i].open == record->open && strncmp(list[i].ssid, record->ssid, sizeof(record->ssid) - 1) == 0) {
            const bool better = record->supported != list[i].supported ? record->supported
                                                                       : record->rssi > list[i].rssi;
            if (!better) return count;
            remove_at(list, count--, i);
            break;
        }
    }

    size_t position = 0;
    while (position < count && list[position].rssi >= record->rssi) ++position;
    if (position == WIFI_NETWORK_LIMIT) return count;

    if (count == WIFI_NETWORK_LIMIT) --count; /* the weakest one drops out */
    memmove(&list[position + 1], &list[position], (count - position) * sizeof(*list));
    list[position] = *record;
    list[position].ssid[sizeof(record->ssid) - 1] = 0;
    return count + 1;
}

/* Length of the valid UTF-8 sequence at the start of text, or 0. The narrower
 * ranges of the second byte exclude overlong forms, surrogates and code points
 * above U+10FFFF. */
static size_t utf8_length(const unsigned char *text, size_t available)
{
    const unsigned char lead = text[0];
    if (lead < 0x80) return 1;
    if (lead < 0xC2 || lead > 0xF4) return 0;
    const size_t length = lead < 0xE0 ? 2 : lead < 0xF0 ? 3 : 4;
    if (length > available) return 0;

    const unsigned char lowest = lead == 0xE0 ? 0xA0 : lead == 0xF0 ? 0x90 : 0x80;
    const unsigned char highest = lead == 0xED ? 0x9F : lead == 0xF4 ? 0x8F : 0xBF;
    if (text[1] < lowest || text[1] > highest) return 0;
    for (size_t i = 2; i < length; ++i) {
        if (text[i] < 0x80 || text[i] > 0xBF) return 0;
    }
    return length;
}

static bool is_control(const unsigned char *text)
{
    return text[0] < 0x20 || text[0] == 0x7F || (text[0] == 0xC2 && text[1] < 0xA0);
}

void wifi_rules_display_ssid(char out[33], const char *ssid)
{
    const unsigned char *text = (const unsigned char *)ssid;
    size_t size = 0;
    while (size < 32 && text[size]) ++size;

    size_t written = 0;
    for (size_t i = 0; i < size;) {
        const size_t length = utf8_length(text + i, size - i);
        if (length == 0 || is_control(text + i)) {
            out[written++] = '?';
            i += length ? length : 1;
        } else {
            memcpy(out + written, text + i, length);
            written += length;
            i += length;
        }
    }
    out[written] = 0;
}
