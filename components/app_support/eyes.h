#pragma once

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* The eyes of the standby animation. They are drawn into a strip as wide as the screen, meant to sit
 * in its vertical centre: y0 = (360 - EYES_H) / 2. */
#define EYES_W 360
#define EYES_H 130

#define EYES_OPENING_MS 700
#define EYES_CLOSING_MS 700

#define EYES_BLINK_MS 5000 /* from the start of the opening to the first blink, and between blinks */

typedef enum { EYES_LOOKING, EYES_CLOSING } eyes_phase_t; /* looking begins with the opening */

/* Fills the whole strip of EYES_W x EYES_H host-endian RGB565 pixels. The openness runs from
 * 0 (closed, all black) to 1000 (open). Not reentrant. */
void eyes_draw(uint16_t *rgb565, int openness);

/* The openness at a time counted from the start of the phase. */
int eyes_openness(eyes_phase_t phase, uint32_t elapsed_ms);

#ifdef __cplusplus
}
#endif
