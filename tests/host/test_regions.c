#include "check.h"
#include "regions.h"
#include <stdbool.h>
#include <string.h>
#include <time.h>

static const region_t *city(const char *name)
{
    for (size_t i = 0; i < region_count(); ++i) {
        if (!strcmp(region_at(i)->city, name)) return region_at(i);
    }
    fprintf(stderr, "no city %s\n", name);
    exit(1);
}

static void list_is_consistent(void)
{
    static const char *const countries[] = {
        "01", "AT", "AU", "BE", "BG", "BR", "CA", "CH", "CN", "CY", "CZ", "DE", "DK", "EE", "ES", "FI",
        "FR", "GB", "GR", "HK", "HR", "HU", "IE", "IN", "IS", "IT", "JP", "KR", "LI", "LT", "LU", "LV",
        "MT", "MX", "NL", "NO", "NZ", "PL", "PT", "RO", "SE", "SI", "SK", "TW", "US"};
    CHECK(region_at(0)->id == REGION_DEFAULT && !strcmp(region_at(0)->tz, "UTC0"));
    CHECK(!region_at(region_count()));
    for (size_t i = 0; i < region_count(); ++i) {
        const region_t *region = region_at(i);
        for (size_t j = 0; j < i; ++j) CHECK(region_at(j)->id != region->id);
        if (i > 1) CHECK(strcmp(region_at(i - 1)->city, region->city) < 0);
        for (const char *c = region->city; *c; ++c) CHECK(*c >= ' ' && *c <= '~');
        bool known = false;
        for (size_t j = 0; j < sizeof(countries) / sizeof(countries[0]); ++j) {
            known |= !strcmp(region->country, countries[j]);
        }
        CHECK(known);
    }
}

static void selection_falls_back_to_utc(void)
{
    CHECK(region_current()->id == REGION_DEFAULT);
    region_select(city("Warsaw")->id);
    CHECK(region_current() == city("Warsaw"));
    region_select(255);
    CHECK(region_current()->id == REGION_DEFAULT);
}

/* Minutes east of UTC at noon UTC of the 15th of the month in 2026. */
static int offset(const char *name, int month)
{
    CHECK(!setenv("TZ", city(name)->tz, 1));
    tzset();
    /* Days from 1970-01-01 to 2026-01-15 and 2026-07-15. */
    const time_t instant = (month == 1 ? 20468 : 20649) * (time_t)86400 + 12 * 3600;
    struct tm local = *localtime(&instant);
    const int day = local.tm_mday - 15;
    return day * 24 * 60 + (local.tm_hour - 12) * 60 + local.tm_min;
}

static void rules_give_real_offsets(void)
{
    static const struct { const char *city; int january, july; } expected[] = {
        {"Warsaw", 60, 120},    {"New York", -300, -240}, {"Kolkata", 330, 330},
        {"Kathmandu", 345, 345}, {"Sydney", 660, 600},    {"Sao Paulo", -180, -180},
    };
    for (size_t i = 0; i < sizeof(expected) / sizeof(expected[0]); ++i) {
        CHECK(offset(expected[i].city, 1) == expected[i].january);
        CHECK(offset(expected[i].city, 7) == expected[i].july);
    }
}

static bool named(const char *abbreviation, const char *expected)
{
    char name[16];
    region_zone_name(abbreviation, name, sizeof(name));
    return !strcmp(name, expected);
}

static void numeric_zones_read_as_utc_offsets(void)
{
    CHECK(named("CEST", "CEST"));
    CHECK(named("UTC", "UTC"));
    CHECK(named("-03", "UTC-3"));
    CHECK(named("+11", "UTC+11"));
    CHECK(named("+00", "UTC+0"));
    CHECK(named("+0545", "UTC+5:45"));
    CHECK(named("+0330", "UTC+3:30"));
}

int main(void)
{
    list_is_consistent();
    selection_falls_back_to_utc();
    rules_give_real_offsets();
    numeric_zones_read_as_utc_offsets();
    printf("regions: OK\n");
    return 0;
}
