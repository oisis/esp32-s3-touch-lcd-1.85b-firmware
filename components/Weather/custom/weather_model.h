// Modified from the Waveshare factory application; see NOTICE.
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "ui_text.h"

#define WEATHER_PLACES_MAX 5

typedef enum {
    WEATHER_UNKNOWN, WEATHER_SUNNY, WEATHER_CLOUDY, WEATHER_OVERCAST,
    WEATHER_RAIN, WEATHER_THUNDER, WEATHER_SNOW, WEATHER_FOG, WEATHER_NIGHT, WEATHER_ICON_COUNT
} weather_condition_t;

typedef struct {
    char city[48];
    char date[20]; /* local time of the reading at the place */
    char weather[48];
    char temp[16];
    char humi[16];
    char wind_speed[16];
    char wind_dir[8];
    weather_condition_t condition;
} weather_data_t;

typedef struct {
    char name[48];
    char area[64];
    int16_t latitude, longitude; /* hundredths of a degree: enough for the forecast grid */
} weather_place_t;

/* Terminated strings, a name and coordinates on the globe. */
bool weather_place_valid(const weather_place_t *place);

/* The URLs are empty when they do not fit. */
bool weather_forecast_url(char *out, size_t capacity, const weather_place_t *place);
bool weather_search_url(char *out, size_t capacity, const char *query, ui_lang_t language);

bool weather_parse_json(const char *json, size_t length, const char *city, weather_data_t *out);
/* Returns the number of places, or -1 for a bad answer. */
int weather_parse_places(const char *json, size_t length, weather_place_t places[WEATHER_PLACES_MAX]);
