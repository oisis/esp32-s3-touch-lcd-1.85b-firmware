/* The time line a computer sends over USB: "TIME <unix seconds>[.<milliseconds>]\n",
 * UTC, with an optional '\r'. Free of ESP-IDF. */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define TIME_LINE_LIMIT 32

/* Zero it before the first byte. */
typedef struct {
    char text[TIME_LINE_LIMIT];
    size_t length;
    bool too_long;
} time_line_t;

typedef enum {
    TIME_LINE_NONE,    /* no complete time line yet */
    TIME_LINE_VALID,
    TIME_LINE_INVALID, /* starts with "TIME " but cannot be used */
} time_line_result_t;

/* Takes the next byte of the port. unix_ms is written only for TIME_LINE_VALID;
 * the accepted years are 2025-2099. */
time_line_result_t time_line_push(time_line_t *line, char byte, int64_t *unix_ms);

#ifdef __cplusplus
}
#endif
