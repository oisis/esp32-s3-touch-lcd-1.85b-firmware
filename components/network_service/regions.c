#include "regions.h"
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* The rules are the footers of the TZif files of tzdata 2026f. A new city takes the next free id. */
static const region_t regions[] = {
    {0, "UTC", "UTC0", "01", 0, 0},
    {1, "Adelaide", "ACST-9:30ACDT,M10.1.0,M4.1.0/3", "AU", -3493, 13860},
    {2, "Amsterdam", "CET-1CEST,M3.5.0,M10.5.0/3", "NL", 5237, 489},
    {3, "Anchorage", "AKST9AKDT,M3.2.0,M11.1.0", "US", 6122, -14990},
    {4, "Athens", "EET-2EEST,M3.5.0/3,M10.5.0/4", "GR", 3798, 2373},
    {5, "Auckland", "NZST-12NZDT,M9.5.0,M4.1.0/3", "NZ", -3685, 17476},
    {6, "Azores", "<-01>1<+00>,M3.5.0/0,M10.5.0/1", "PT", 3774, -2567},
    {7, "Bangkok", "<+07>-7", "01", 1375, 10050},
    {8, "Berlin", "CET-1CEST,M3.5.0,M10.5.0/3", "DE", 5252, 1341},
    {9, "Bogota", "<-05>5", "01", 461, -7408},
    {10, "Brisbane", "AEST-10", "AU", -2747, 15303},
    {11, "Brussels", "CET-1CEST,M3.5.0,M10.5.0/3", "BE", 5085, 435},
    {12, "Bucharest", "EET-2EEST,M3.5.0/3,M10.5.0/4", "RO", 4443, 2611},
    {13, "Buenos Aires", "<-03>3", "01", -3461, -5838},
    {14, "Cairo", "EET-2EEST,M4.5.5/0,M10.5.4/24", "01", 3006, 3125},
    {15, "Cape Verde", "<-01>1", "01", 1493, -2351},
    {16, "Caracas", "<-04>4", "01", 1049, -6688},
    {17, "Chicago", "CST6CDT,M3.2.0,M11.1.0", "US", 4185, -8765},
    {18, "Copenhagen", "CET-1CEST,M3.5.0,M10.5.0/3", "DK", 5568, 1257},
    {19, "Darwin", "ACST-9:30", "AU", -1246, 13084},
    {20, "Denver", "MST7MDT,M3.2.0,M11.1.0", "US", 3974, -10498},
    {21, "Dhaka", "<+06>-6", "01", 2371, 9041},
    {22, "Dubai", "<+04>-4", "01", 2508, 5531},
    {23, "Dublin", "GMT0IST,M3.5.0/1,M10.5.0", "IE", 5333, -625},
    {24, "Halifax", "AST4ADT,M3.2.0,M11.1.0", "CA", 4464, -6358},
    {25, "Helsinki", "EET-2EEST,M3.5.0/3,M10.5.0/4", "FI", 6017, 2494},
    {26, "Hong Kong", "HKT-8", "HK", 2225, 11417},
    {27, "Honolulu", "HST10", "US", 2131, -15786},
    {28, "Istanbul", "<+03>-3", "01", 4101, 2895},
    {29, "Jakarta", "WIB-7", "01", -621, 10685},
    {30, "Jerusalem", "IST-2IDT,M3.4.4/26,M10.5.0", "01", 3177, 3522},
    {31, "Johannesburg", "SAST-2", "01", -2620, 2804},
    {32, "Kabul", "<+0430>-4:30", "01", 3453, 6917},
    {33, "Karachi", "PKT-5", "01", 2486, 6701},
    {34, "Kathmandu", "<+0545>-5:45", "01", 2770, 8532},
    {35, "Kolkata", "IST-5:30", "IN", 2256, 8836},
    {36, "Kyiv", "EET-2EEST,M3.5.0/3,M10.5.0/4", "01", 5045, 3052},
    {37, "Lagos", "WAT-1", "01", 645, 339},
    {38, "Lima", "<-05>5", "01", -1204, -7703},
    {39, "Lisbon", "WET0WEST,M3.5.0/1,M10.5.0", "PT", 3873, -915},
    {40, "London", "GMT0BST,M3.5.0/1,M10.5.0", "GB", 5151, -13},
    {41, "Los Angeles", "PST8PDT,M3.2.0,M11.1.0", "US", 3405, -11824},
    {42, "Madrid", "CET-1CEST,M3.5.0,M10.5.0/3", "ES", 4042, -370},
    {43, "Manila", "PST-8", "01", 1460, 12098},
    {44, "Mexico City", "CST6", "MX", 1943, -9913},
    {45, "Moscow", "MSK-3", "01", 5575, 3762},
    {46, "Nairobi", "EAT-3", "01", -128, 3682},
    {47, "New York", "EST5EDT,M3.2.0,M11.1.0", "US", 4071, -7401},
    {48, "Noumea", "<+11>-11", "01", -2227, 16645},
    {49, "Oslo", "CET-1CEST,M3.5.0,M10.5.0/3", "NO", 5991, 1075},
    {50, "Paris", "CET-1CEST,M3.5.0,M10.5.0/3", "FR", 4885, 235},
    {51, "Perth", "AWST-8", "AU", -3195, 11586},
    {52, "Phoenix", "MST7", "US", 3345, -11207},
    {53, "Prague", "CET-1CEST,M3.5.0,M10.5.0/3", "CZ", 5009, 1442},
    {54, "Reykjavik", "GMT0", "IS", 6414, -2190},
    {55, "Riyadh", "<+03>-3", "01", 2469, 4672},
    {56, "Rome", "CET-1CEST,M3.5.0,M10.5.0/3", "IT", 4189, 1251},
    {57, "Santiago", "<-04>4<-03>,M9.1.6/24,M4.1.6/24", "01", -3346, -7065},
    {58, "Sao Paulo", "<-03>3", "BR", -2355, -4664},
    {59, "Seoul", "KST-9", "KR", 3757, 12698},
    {60, "Shanghai", "CST-8", "CN", 3122, 12146},
    {61, "Singapore", "<+08>-8", "01", 137, 10380},
    {62, "St. John's", "NST3:30NDT,M3.2.0,M11.1.0", "CA", 4756, -5271},
    {63, "Stockholm", "CET-1CEST,M3.5.0,M10.5.0/3", "SE", 5933, 1807},
    {64, "Sydney", "AEST-10AEDT,M10.1.0,M4.1.0/3", "AU", -3387, 15121},
    {65, "Taipei", "CST-8", "TW", 2505, 12153},
    {66, "Tehran", "<+0330>-3:30", "01", 3569, 5142},
    {67, "Tokyo", "JST-9", "JP", 3569, 13969},
    {68, "Toronto", "EST5EDT,M3.2.0,M11.1.0", "CA", 4365, -7938},
    {69, "Vancouver", "MST7", "CA", 4928, -12312},
    {70, "Vienna", "CET-1CEST,M3.5.0,M10.5.0/3", "AT", 4821, 1637},
    {71, "Warsaw", "CET-1CEST,M3.5.0,M10.5.0/3", "PL", 5223, 2101},
    {72, "Yangon", "<+0630>-6:30", "01", 1681, 9616},
    {73, "Zurich", "CET-1CEST,M3.5.0,M10.5.0/3", "CH", 4737, 855},
};

static const region_t *selected = &regions[REGION_DEFAULT];

size_t region_count(void)
{
    return sizeof(regions) / sizeof(regions[0]);
}

const region_t *region_at(size_t index)
{
    return index < region_count() ? &regions[index] : NULL;
}

void region_select(uint8_t id)
{
    selected = &regions[REGION_DEFAULT];
    for (size_t i = 0; i < region_count(); ++i) {
        if (regions[i].id == id) selected = &regions[i];
    }
}

const region_t *region_current(void)
{
    return selected;
}

void region_zone_name(const char *abbreviation, char *out, size_t size)
{
    const char sign = abbreviation[0];
    if (sign != '+' && sign != '-') {
        snprintf(out, size, "%s", abbreviation);
        return;
    }
    const int number = atoi(abbreviation + 1);
    const bool with_minutes = strlen(abbreviation + 1) > 2;
    const int hours = with_minutes ? number / 100 : number;
    const int minutes = with_minutes ? number % 100 : 0;
    if (minutes) snprintf(out, size, "UTC%c%d:%02d", sign, hours, minutes);
    else snprintf(out, size, "UTC%c%d", sign, hours);
}
