#include "check.h"
#include "ui_text.h"
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

/* The code point at *text, which is moved past it; -1 for a broken or overlong sequence.
   Three and four byte sequences are rejected: no text needs them. */
static long next_code_point(const unsigned char **text)
{
    const unsigned char *c = *text;
    if (c[0] < 0x80) {
        *text = c + 1;
        return c[0];
    }
    if (c[0] < 0xC2 || c[0] > 0xDF || (c[1] & 0xC0) != 0x80) return -1;
    *text = c + 2;
    return ((c[0] & 0x1F) << 6) | (c[1] & 0x3F);
}

/* ASCII, newline, the degree sign and the letters that scripts/gen_fonts.sh puts in every ui_font_*. */
static bool font_has(long code)
{
    static const long extra[] = {
        '\n', 0xB0, 0xA1, 0xAB, 0xBB, 0xBF, 0x152, 0x153, 0x178,
        0x104, 0x105, 0x106, 0x107, 0x118, 0x119, 0x141,
        0x142, 0x143, 0x144, 0x15A, 0x15B, 0x179, 0x17A, 0x17B, 0x17C,
    };
    if ((code >= 0x20 && code <= 0x7E) || (code >= 0xC0 && code <= 0xFF)) return true;
    for (size_t i = 0; i < sizeof(extra) / sizeof(extra[0]); ++i) {
        if (code == extra[i]) return true;
    }
    return false;
}

/* The printf conversions of a text in order, separated by spaces; false if one is incomplete. */
static bool conversions(const char *text, char *out, size_t size)
{
    size_t used = 0;
    out[0] = '\0';
    for (const char *c = strchr(text, '%'); c; c = strchr(c, '%')) {
        size_t length = 1 + strspn(c + 1, "-+ #0123456789.*hlzjtL");
        if (!c[length] || !strchr("diuoxXfFeEgGcsp%", c[length])) return false;
        ++length;
        used += (size_t)snprintf(out + used, size - used, "%.*s ", (int)length, c);
        CHECK(used < size);
        c += length;
    }
    return true;
}

static void test_texts(void)
{
    for (int id = 0; id < TXT_COUNT; ++id) {
        for (int lang = 0; lang < UI_LANG_COUNT; ++lang) {
            const char *text = ui_text_in((ui_lang_t)lang, (ui_text_id_t)id);
            if (!text || !text[0]) {
                fprintf(stderr, "text %d is missing in language %d\n", id, lang);
                exit(1);
            }
            for (const unsigned char *c = (const unsigned char *)text; *c;) {
                CHECK(font_has(next_code_point(&c)));
            }
        }
        char english[64], other[64];
        CHECK(conversions(ui_text_in(UI_LANG_EN, (ui_text_id_t)id), english, sizeof(english)));
        for (int lang = 0; lang < UI_LANG_COUNT; ++lang) {
            CHECK(conversions(ui_text_in((ui_lang_t)lang, (ui_text_id_t)id), other, sizeof(other)));
            if (strcmp(english, other) != 0) {
                fprintf(stderr, "text %d: \"%s\" in English, \"%s\" in language %d\n", id, english, other, lang);
                exit(1);
            }
        }
    }
}

/* The text must fit, with its terminator, the buffer the screen copies it into. */
static void check_fits(ui_text_id_t id, size_t size)
{
    for (int lang = 0; lang < UI_LANG_COUNT; ++lang) {
        CHECK(strlen(ui_text_in((ui_lang_t)lang, id)) < size);
    }
}

static void test_buffers(void)
{
    for (int id = TXT_WIND_N; id <= TXT_WIND_NW; ++id) {
        check_fits((ui_text_id_t)id, 8);                            /* weather wind_dir */
    }
    for (int id = TXT_WX_SUNNY; id <= TXT_WX_UNKNOWN; ++id) check_fits((ui_text_id_t)id, 32); /* weather */
    for (int id = TXT_WEATHER_ERR_MEMORY; id <= TXT_WEATHER_ERR_DOWNLOAD; ++id) {
        check_fits((ui_text_id_t)id, 64);                           /* weather message */
    }
    check_fits(TXT_WIFI_NEXT, 24);                                  /* keyboard submit_text_ */
    check_fits(TXT_WIFI_CONNECT, 24);
    for (int id = TXT_PHOTO_OPEN; id <= TXT_FILES_NONE; ++id) {
        check_fits((ui_text_id_t)id, 128);                          /* photos message_ */
    }

    for (int lang = 0; lang < UI_LANG_COUNT; ++lang) {
        ui_lang_set((ui_lang_t)lang);
        char out[128];
        CHECK(snprintf(out, sizeof(out), tr(TXT_WEATHER_ERR_HTTP), 999) < 64);
        CHECK(snprintf(out, sizeof(out), tr(TXT_MIC_VOLUME), 100) < 20);
        CHECK(snprintf(out, sizeof(out), tr(TXT_BUTTON_COUNT), (unsigned long)UINT32_MAX) < 32);
        CHECK(snprintf(out, sizeof(out), tr(TXT_BUTTON_SUMMARY), 1) < 32);
        CHECK(snprintf(out, sizeof(out), tr(TXT_REMOTE_PAIR_HINT), "ESP32-S3 Remote") < 200);
        CHECK(snprintf(out, sizeof(out), tr(TXT_GRAVITY_SCORE), -99999) < 32);
        CHECK(snprintf(out, sizeof(out), tr(TXT_GRAVITY_WON), -99999) < 64);
        CHECK(snprintf(out, sizeof(out), tr(TXT_GRAVITY_LOST), -99999) < 64);
        CHECK(snprintf(out, sizeof(out), "RTC: %s   IMU: %s", tr(TXT_SENSOR_NONE), tr(TXT_SENSOR_NONE)) < 80);
        for (int id = TXT_MIC_ERR_MEMORY; id <= TXT_MIC_ERR_CLOSE; ++id) {
            const char *format = tr((ui_text_id_t)id);              /* mic test shown */
            CHECK(snprintf(out, sizeof(out), format, "Recorder") < 48);
        }
        CHECK(snprintf(out, sizeof(out), tr(TXT_MIC_TIME), 10ul, 0ul, 10ul, 0ul) < 40);
    }
}

static void check_decimal(const char *number, const char *expected)
{
    char out[32];
    snprintf(out, sizeof(out), "%s", number);
    CHECK(ui_decimal(out) == out);
    CHECK(strcmp(out, expected) == 0);
}

static void test_language(void)
{
    CHECK(ui_lang() == UI_LANG_EN); /* nothing has set it yet */
    /* The settings store these values. */
    CHECK(UI_LANG_PL == 0 && UI_LANG_EN == 1 && UI_LANG_ES == 2);
    CHECK(UI_LANG_FR == 3 && UI_LANG_DE == 4 && UI_LANG_PT == 5);

    ui_lang_set(UI_LANG_PL);
    CHECK(strcmp(tr(TXT_WIFI_CONNECT), "Po\xC5\x82\xC4\x85" "cz") == 0);
    check_decimal("128.00 GB", "128,00 GB");
    check_decimal("-3.5", "-3,5");
    check_decimal("--", "--");
    check_decimal("", "");

    ui_lang_set(UI_LANG_EN);
    CHECK(ui_lang() == UI_LANG_EN);
    CHECK(strcmp(tr(TXT_WIFI_CONNECT), "Connect") == 0);
    check_decimal("128.00 GB", "128.00 GB");

    for (int lang = UI_LANG_ES; lang < UI_LANG_COUNT; ++lang) {
        ui_lang_set((ui_lang_t)lang);
        CHECK(ui_lang() == (ui_lang_t)lang);
        check_decimal("128.00 GB", "128,00 GB");
    }
}

static void test_out_of_range(void)
{
    CHECK(strcmp(tr(TXT_COUNT), "") == 0);
    CHECK(strcmp(tr((ui_text_id_t)-1), "") == 0);
    CHECK(strcmp(ui_text_in(UI_LANG_EN, (ui_text_id_t)10000), "") == 0);

    const int unknown[] = {UI_LANG_COUNT, 255, -1};
    for (size_t i = 0; i < sizeof(unknown) / sizeof(unknown[0]); ++i) {
        ui_lang_set(UI_LANG_PL);
        ui_lang_set((ui_lang_t)unknown[i]);
        CHECK(ui_lang() == UI_LANG_EN);
        CHECK(ui_text_in((ui_lang_t)unknown[i], TXT_BACK) == ui_text_in(UI_LANG_EN, TXT_BACK));
    }
}

int main(void)
{
    test_language(); /* first: it checks the default */
    test_texts();
    test_buffers();
    test_out_of_range();
    puts("ui_text: OK");
    return 0;
}
