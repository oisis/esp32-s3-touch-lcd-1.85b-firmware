// Bluetooth LE media remote: the keys of a media keyboard for any phone or computer,
// and the Apple Media Service for the title on an iPhone or iPad.
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "ams_parse.h"
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

#define MEDIA_REMOTE_NAME "ESP32-S3 Remote"

typedef enum {
    MEDIA_REMOTE_STARTING,
    MEDIA_REMOTE_PAIRING,   /* visible to every device */
    MEDIA_REMOTE_WAITING,   /* only paired devices may connect */
    MEDIA_REMOTE_CONNECTED,
} media_remote_state_t;

typedef struct {
    media_remote_state_t state;
    bool has_track;         /* the device tells what it plays */
    uint8_t paired;         /* number of remembered devices */
    ams_track_t track;
} media_remote_status_t;

typedef enum {
    MEDIA_REMOTE_PLAY_PAUSE,
    MEDIA_REMOTE_NEXT,
    MEDIA_REMOTE_PREVIOUS,
    MEDIA_REMOTE_VOLUME_UP,
    MEDIA_REMOTE_VOLUME_DOWN,
    MEDIA_REMOTE_PAIR,      /* let a new device in; drops the current connection */
    MEDIA_REMOTE_CANCEL,    /* back to the paired devices */
    MEDIA_REMOTE_FORGET,    /* delete all pairings */
} media_remote_command_t;

/* Both block, and need a task with an internal stack: pairings are kept in flash. */
esp_err_t media_remote_start(void);
void media_remote_stop(void);

/* These two never block for long and work from any task. */
void media_remote_send(media_remote_command_t command);
void media_remote_get(media_remote_status_t *status);

/* Percent, or 0xff if unknown. */
void media_remote_set_battery(uint8_t percent);

#ifdef __cplusplus
}
#endif
