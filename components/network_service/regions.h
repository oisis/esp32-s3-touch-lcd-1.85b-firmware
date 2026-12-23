// Cities for the time zone choice. One choice also sets the Wi-Fi country.
#pragma once
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    uint8_t id;          /* stored in the settings: never reuse or renumber */
    const char *city;    /* English name, not translated; ASCII */
    const char *tz;      /* POSIX rule from tzdata */
    const char *country; /* Wi-Fi country code known to ESP-IDF, or "01" for the world-safe mode */
    int16_t latitude, longitude; /* hundredths of a degree, for the weather; 0, 0 for UTC */
} region_t;

#define REGION_DEFAULT 0 /* UTC, "01" */

/* The list in display order: UTC first, then by city name. */
size_t region_count(void);
const region_t *region_at(size_t index);

/* Call once at boot, before the network starts. An unknown id selects the default one. */
void region_select(uint8_t id);
const region_t *region_current(void);

/* The zone abbreviation of strftime("%Z") for the screen: "-03" becomes "UTC-3", "+0545" "UTC+5:45". */
void region_zone_name(const char *abbreviation, char *out, size_t size);

#ifdef __cplusplus
}
#endif
