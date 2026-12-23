// Entity Update messages of the Apple Media Service: what an iPhone or iPad is playing.
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

enum { AMS_ENTITY_PLAYER = 0, AMS_ENTITY_TRACK = 2 };
enum { AMS_PLAYER_PLAYBACK = 1 };
enum { AMS_TRACK_ARTIST = 0, AMS_TRACK_TITLE = 2 };

typedef struct {
    bool playing;
    char title[96];
    char artist[64];
} ams_track_t;

/* Applies one message. Returns false and leaves the track alone if it holds nothing of use. */
bool ams_parse_update(const uint8_t *data, size_t size, ams_track_t *track);

#ifdef __cplusplus
}
#endif
