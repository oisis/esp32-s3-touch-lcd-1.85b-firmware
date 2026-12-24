#include "check.h"
#include "wifi_rules.h"
#include <string.h>

static void test_disconnect(void)
{
    const uint8_t password_reasons[] = {14, 15, 202, 204};
    for (size_t i = 0; i < sizeof(password_reasons); ++i) {
        wifi_join_failures_t failures = {0};
        CHECK(wifi_rules_disconnect(&failures, password_reasons[i]) == WIFI_JOIN_ERR_NONE);
        CHECK(wifi_rules_disconnect(&failures, password_reasons[i]) == WIFI_JOIN_ERR_PASSWORD);
    }

    wifi_join_failures_t failures = {0};
    CHECK(wifi_rules_disconnect(&failures, 15) == WIFI_JOIN_ERR_NONE);
    CHECK(wifi_rules_disconnect(&failures, 201) == WIFI_JOIN_ERR_NONE);
    CHECK(wifi_rules_disconnect(&failures, 8) == WIFI_JOIN_ERR_NONE);
    CHECK(wifi_rules_disconnect(&failures, 204) == WIFI_JOIN_ERR_PASSWORD);
    CHECK(wifi_rules_disconnect(&failures, 201) == WIFI_JOIN_ERR_NOT_FOUND);
    for (int i = 0; i < 600; ++i) CHECK(wifi_rules_disconnect(&failures, 15) == WIFI_JOIN_ERR_PASSWORD);

    failures = (wifi_join_failures_t){0};
    CHECK(wifi_rules_disconnect(&failures, 210) == WIFI_JOIN_ERR_SECURITY);
    CHECK(wifi_rules_disconnect(&failures, 211) == WIFI_JOIN_ERR_SECURITY);
    const uint8_t retried[] = {2, 8, 200, 203, 205, 212, 0, 255};
    for (size_t i = 0; i < sizeof(retried); ++i) {
        CHECK(wifi_rules_disconnect(&failures, retried[i]) == WIFI_JOIN_ERR_NONE);
        CHECK(wifi_rules_disconnect(&failures, retried[i]) == WIFI_JOIN_ERR_NONE);
    }
}

static void test_timeout(void)
{
    wifi_join_failures_t failures = {0};
    CHECK(wifi_rules_timeout(&failures, false) == WIFI_JOIN_ERR_TIMEOUT);
    CHECK(wifi_rules_timeout(&failures, true) == WIFI_JOIN_ERR_OTHER);
    wifi_rules_disconnect(&failures, 201);
    CHECK(wifi_rules_timeout(&failures, true) == WIFI_JOIN_ERR_NOT_FOUND);
    wifi_rules_disconnect(&failures, 15);
    CHECK(wifi_rules_timeout(&failures, true) == WIFI_JOIN_ERR_PASSWORD);
}

static void check_display(const char *ssid, const char *expected)
{
    char out[33];
    memset(out, 'x', sizeof(out));
    wifi_rules_display_ssid(out, ssid);
    CHECK(strcmp(out, expected) == 0);
    CHECK(strlen(out) <= strlen(ssid));
}

static void test_display_ssid(void)
{
    check_display("", "");
    check_display("home 2.4", "home 2.4");
    check_display("Dom \xC5\xBB\xC3\xB3\xC5\x82w", "Dom \xC5\xBB\xC3\xB3\xC5\x82w");
    check_display("\xE2\x82\xAC \xF0\x9F\x8F\xA0 \xF4\x8F\xBF\xBF", "\xE2\x82\xAC \xF0\x9F\x8F\xA0 \xF4\x8F\xBF\xBF");
    check_display("\xC2\xA0\xED\x9F\xBF\xEE\x80\x80", "\xC2\xA0\xED\x9F\xBF\xEE\x80\x80");

    /* control characters */
    check_display("\n", "?");
    check_display("a\tb\x1F\x7F", "a?b??");
    check_display("\xC2\x80|\xC2\x9F", "?|?");

    /* truncated and stray bytes */
    check_display("ab\xF0", "ab?");
    check_display("\xF0\x9F\x8F", "???");
    check_display("\xC5", "?");
    check_display("\xC5" "a", "?a");
    check_display("\x80\xBF\xFF\xF5", "????");

    /* overlong forms, surrogates, above U+10FFFF */
    check_display("\xC0\xAF\xC1\xBF", "????");
    check_display("\xE0\x80\xAF", "???");
    check_display("\xF0\x80\x80\xAF", "????");
    check_display("\xED\xA0\x80", "???");
    check_display("\xF4\x90\x80\x80", "????");

    check_display("0123456789abcdef0123456789abcdef", "0123456789abcdef0123456789abcdef");
    check_display("0123456789abcdef0123456789abcd\xC5\xBB", "0123456789abcdef0123456789abcd\xC5\xBB");

    /* a name that fills the array without a terminator is cut at 32 bytes */
    char full[33], out[33];
    memset(full, 'a', sizeof(full));
    full[31] = (char)0xC5;
    wifi_rules_display_ssid(out, full);
    CHECK(strlen(out) == 32 && out[31] == '?');
}

static wifi_network_t list[WIFI_NETWORK_LIMIT];
static size_t count;

static void add(const char *ssid, int rssi, bool open, bool supported)
{
    wifi_network_t record = {.rssi = (int8_t)rssi, .open = open, .supported = supported};
    strncpy(record.ssid, ssid, sizeof(record.ssid) - 1);
    count = wifi_rules_add_network(list, count, &record);
}

static void test_reduce(void)
{
    count = 0;
    add("", -10, true, true);
    CHECK(count == 0);

    add("home", -70, false, true);
    add("home", -40, true, true); /* open clone stays separate */
    add("home", -55, false, true);
    add("home", -80, false, true);
    add("corp", -60, false, false);
    CHECK(count == 3);
    CHECK(list[0].open && list[0].rssi == -40);
    CHECK(!list[1].open && list[1].rssi == -55);
    CHECK(strcmp(list[2].ssid, "corp") == 0 && !list[2].supported);
}

static void test_supported_wins(void)
{
    count = 0;
    add("mixed", -40, false, false);
    add("other", -50, false, true);
    add("mixed", -70, false, true); /* weaker, but it can be joined */
    CHECK(count == 2);
    CHECK(strcmp(list[1].ssid, "mixed") == 0 && list[1].supported && list[1].rssi == -70);
    add("mixed", -30, false, false);
    CHECK(count == 2 && list[1].supported && list[1].rssi == -70);
    add("mixed", -45, false, true);
    CHECK(count == 2 && list[0].supported && list[0].rssi == -45);
}

static void test_overflow(void)
{
    char ssid[8];
    count = 0;
    for (int i = 0; i < 40; ++i) { /* weakest first, so later ones push out earlier ones */
        snprintf(ssid, sizeof(ssid), "n%d", i);
        add(ssid, -90 + i, false, true);
    }
    CHECK(count == WIFI_NETWORK_LIMIT);
    for (size_t i = 0; i < count; ++i) CHECK(list[i].rssi == -51 - (int)i);

    add("weak", -100, false, true);
    CHECK(count == WIFI_NETWORK_LIMIT && list[count - 1].rssi == -74);
    add("n16", -20, false, true); /* the weakest kept one gets stronger */
    CHECK(count == WIFI_NETWORK_LIMIT && strcmp(list[0].ssid, "n16") == 0);
    CHECK(strcmp(list[count - 1].ssid, "n17") == 0);
}

static void test_equal_and_long(void)
{
    count = 0;
    for (int i = 0; i < 30; ++i) {
        char ssid[8];
        snprintf(ssid, sizeof(ssid), "e%d", i);
        add(ssid, -50, false, true);
    }
    CHECK(count == WIFI_NETWORK_LIMIT);
    CHECK(strcmp(list[0].ssid, "e0") == 0 && strcmp(list[count - 1].ssid, "e23") == 0);

    const char *longest = "0123456789abcdef0123456789abcdef";
    count = 0;
    add(longest, -60, false, true);
    add(longest, -50, false, true);
    CHECK(count == 1 && strlen(list[0].ssid) == 32 && list[0].rssi == -50);
}

static wifi_attempts_t attempts;

static wifi_radio_step_t step(bool saved, bool connected, int64_t seconds)
{
    return wifi_rules_radio(&attempts, saved, connected, seconds * 1000000);
}

/* Five attempts from the given time on, then the radio stops 12 s after the last. */
static void check_full_set(int64_t start)
{
    for (int i = 0; i < 5; ++i) {
        CHECK(step(true, false, start + 12 * i) == WIFI_RADIO_CONNECT);
        CHECK(step(true, false, start + 12 * i + 11) == WIFI_RADIO_KEEP);
    }
    CHECK(step(true, false, start + 60) == WIFI_RADIO_STOP);
    CHECK(step(true, false, start + 600) == WIFI_RADIO_STOP);
}

static void test_attempts(void)
{
    attempts = (wifi_attempts_t){0};
    check_full_set(0); /* time 0 is a valid start */

    attempts = (wifi_attempts_t){0}; /* a scan or a join asks for a fresh set */
    check_full_set(1000);
}

static void test_connection_resets_attempts(void)
{
    attempts = (wifi_attempts_t){0};
    CHECK(step(true, false, 100) == WIFI_RADIO_CONNECT);
    CHECK(step(true, false, 112) == WIFI_RADIO_CONNECT);
    CHECK(step(true, true, 115) == WIFI_RADIO_KEEP);
    CHECK(step(true, true, 500) == WIFI_RADIO_KEEP);
    check_full_set(501); /* the link is lost: the first attempt starts at once */

    /* An address in the last attempt keeps the radio on. */
    attempts = (wifi_attempts_t){0};
    for (int i = 0; i < 5; ++i) CHECK(step(true, false, 12 * i) == WIFI_RADIO_CONNECT);
    CHECK(step(true, true, 60) == WIFI_RADIO_KEEP);
    CHECK(step(true, false, 61) == WIFI_RADIO_CONNECT);
}

static void test_no_saved_network(void)
{
    attempts = (wifi_attempts_t){0};
    CHECK(step(false, false, 0) == WIFI_RADIO_STOP);
    CHECK(step(false, true, 1) == WIFI_RADIO_KEEP); /* joined, but it could not be saved */
    CHECK(step(false, false, 2) == WIFI_RADIO_STOP);
}

int main(void)
{
    test_disconnect();
    test_timeout();
    test_display_ssid();
    test_reduce();
    test_supported_wins();
    test_overflow();
    test_equal_and_long();
    test_attempts();
    test_connection_resets_attempts();
    test_no_saved_network();
    puts("wifi_rules: OK");
    return 0;
}
