// Modified from the Waveshare factory application; see NOTICE.
#pragma once
#include "weather_model.h"
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum { WEATHER_NO_PLACE, WEATHER_WAIT_NETWORK, WEATHER_LOADING, WEATHER_READY, WEATHER_ERROR } weather_state_t;
typedef struct {
    weather_data_t data; /* data.city is set as soon as there is a place */
    weather_state_t state;
    bool cached;
    uint32_t generation;
    char message[64];
} weather_snapshot_t;

typedef enum { WEATHER_SEARCH_IDLE, WEATHER_SEARCH_BUSY, WEATHER_SEARCH_DONE, WEATHER_SEARCH_ERROR } weather_search_state_t;
typedef struct {
    weather_search_state_t state;
    int count; /* places found, with WEATHER_SEARCH_DONE */
    weather_place_t places[WEATHER_PLACES_MAX];
} weather_search_t;

bool weather_service_start(void);
void weather_service_request_refresh(void);
void weather_service_get_snapshot(weather_snapshot_t *out);
/* Forgets the reading of the old city, saves the new one and fetches its weather. */
void weather_service_set_place(const weather_place_t *place);
/* A new search or a cancel discards the result of the one before. */
void weather_service_search(const char *text);
void weather_service_cancel_search(void);
void weather_service_get_search(weather_search_t *out);

#ifdef __cplusplus
}
#endif
