#include "eyes.h"

#include <math.h>
#include <stdbool.h>
#include <string.h>

/* The left eye; the right one is its mirror image. All in strip pixels. */
#define EYE_LEFT 32.5f      /* outer corner */
#define EYE_WIDTH 125.0f
#define EYE_TOP 30.0f       /* at the outer corner */
#define EYE_DROP 36.0f      /* of the upper edge towards the nose, 16 degrees */
#define EYE_DEPTH 38.0f     /* between the edges where they are furthest apart */
#define EYE_DEEPEST 0.606f  /* where that is, from the outer corner */
#define INNER_ROUNDING 0.65f

#define HALF_W (EYES_W / 2)
#define FIRST_COLUMN 32
#define COLUMNS 126
#define SAMPLES 4           /* per column, for smooth edges */
#define FIXED 64.0f         /* sample edges are kept in 1/64 pixel */

#define GLOW_REACH 26.0f
#define GLOW_ABOVE 1.4f     /* the shading is shorter above the eye than under it */

#define WHITE565 0xF7DF     /* 0xF4F8FF */

#define BLINK_FIRST_MS 2500
#define BLINK_PERIOD_MS 4000
#define BLINK_JITTER_MS 1500
#define BLINK_DOWN_MS 140
#define BLINK_UP_MS 210

typedef struct {
    int16_t top[SAMPLES], bottom[SAMPLES];
    float mean_top, mean_bottom; /* of the samples inside the eye */
    float shape;                 /* 0 at the corners, 1 where the eye is deepest */
    bool used;
} column_t;

/* Not on the stack: it is too large for that. */
static column_t columns[COLUMNS];

static float shape_at(float u)
{
    return u / EYE_DEEPEST * powf((1.0f - u) / (1.0f - EYE_DEEPEST), INNER_ROUNDING);
}

static void build_column(column_t *column, int x, float open)
{
    int inside = 0;
    *column = (column_t){0};
    for (int s = 0; s < SAMPLES; ++s) {
        const float u = (x + (s + 0.5f) / SAMPLES - EYE_LEFT) / EYE_WIDTH;
        if (u <= 0.0f || u >= 1.0f) continue;
        const float shape = shape_at(u);
        const float full = EYE_DEPTH * shape;
        const float bottom = EYE_TOP + EYE_DROP * u + full;
        /* The lid stays straight as it comes down, so the last light is at the deepest place. */
        const float top = fminf(bottom, EYE_TOP + EYE_DROP * u + (1.0f - open) * EYE_DEPTH);
        column->top[s] = (int16_t)(top * FIXED);
        column->bottom[s] = (int16_t)(bottom * FIXED);
        column->mean_top += top;
        column->mean_bottom += bottom;
        column->shape += shape;
        ++inside;
    }
    if (inside == 0) return;
    column->mean_top /= inside;
    column->mean_bottom /= inside;
    column->shape /= inside;
    column->used = true;
}

/* How much of the pixel in row y the eye covers, 0..1. */
static float coverage(const column_t *column, int y)
{
    const int from = y * (int)FIXED, to = from + (int)FIXED;
    int sum = 0;
    for (int s = 0; s < SAMPLES; ++s) {
        const int top = column->top[s] > from ? column->top[s] : from;
        const int bottom = column->bottom[s] < to ? column->bottom[s] : to;
        if (bottom > top) sum += bottom - top;
    }
    return sum / (FIXED * SAMPLES);
}

/* Squared distance from each pixel of a row to the eye: the lower envelope of one parabola per
 * column (Felzenszwalb and Huttenlocher), so no pixel has to search for its nearest edge. */
static void row_distances(float y, float distance2[HALF_W])
{
    float height[COLUMNS], from[COLUMNS];
    uint8_t apex[COLUMNS];
    int last = -1;
    for (int q = 0; q < COLUMNS; ++q) {
        const column_t *column = &columns[q];
        if (!column->used) continue;
        const float d = y < column->mean_top      ? (column->mean_top - y) * GLOW_ABOVE
                        : y > column->mean_bottom ? y - column->mean_bottom
                                                  : 0.0f;
        height[q] = d * d;
        float start = -1e9f;
        while (last >= 0) {
            const int v = apex[last];
            start = (height[q] - height[v] + (float)(q * q - v * v)) / (float)(2 * (q - v));
            if (start > from[last]) break;
            --last;
        }
        ++last;
        apex[last] = (uint8_t)q;
        from[last] = last == 0 ? -1e9f : start;
    }
    for (int x = 0, k = 0; x < HALF_W; ++x) {
        const int q = x - FIRST_COLUMN;
        if (last < 0) {
            distance2[x] = GLOW_REACH * GLOW_REACH;
            continue;
        }
        while (k < last && from[k + 1] < q) ++k;
        const int dx = q - apex[k];
        distance2[x] = (float)(dx * dx) + height[apex[k]];
    }
}

/* Two darker curved strokes follow the lower edge and thin out towards the corners. */
static float strokes(int x, float y)
{
    const int q = x - FIRST_COLUMN;
    if (q < 0 || q >= COLUMNS || !columns[q].used) return 1.0f;
    const float below = y - columns[q].mean_bottom;
    const float nearest = fminf(fabsf(below - 6.0f), fabsf(below - 13.0f));
    const float ink = fmaxf(0.0f, 1.0f - nearest / 2.5f);
    return 1.0f - 0.55f * ink * fminf(columns[q].shape, 1.0f);
}

/* Ordered dithering hides the steps of RGB565 in the dark gradient. */
static uint16_t dithered(float r, float g, float b, int x, int y)
{
    static const uint8_t BAYER[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};
    const float threshold = (BAYER[y & 3][x & 3] + 0.5f) / 16.0f;
    const int r5 = (int)(r * (31.0f / 255.0f) + threshold);
    const int g6 = (int)(g * (63.0f / 255.0f) + threshold);
    const int b5 = (int)(b * (31.0f / 255.0f) + threshold);
    return (uint16_t)(r5 << 11 | g6 << 5 | b5);
}

static void draw_row(uint16_t *row, int y, float glow)
{
    float distance2[HALF_W];
    const float centre = y + 0.5f;
    row_distances(centre, distance2);
    for (int x = 0; x < HALF_W; ++x) {
        const float near = 1.0f - distance2[x] * (1.0f / (GLOW_REACH * GLOW_REACH));
        if (near <= 0.0f) continue;
        const int q = x - FIRST_COLUMN;
        const float covered = q >= 0 && q < COLUMNS && columns[q].used ? coverage(&columns[q], y) : 0.0f;
        uint16_t pixel = WHITE565;
        if (covered < 1.0f) {
            const float shade = glow * near * near * strokes(x, centre) * (1.0f - covered);
            pixel = dithered(46.0f * shade + 244.0f * covered, 62.0f * shade + 248.0f * covered,
                             52.0f * shade + 255.0f * covered, x, y);
        }
        row[x] = pixel;
        row[EYES_W - 1 - x] = pixel;
    }
}

void eyes_draw(uint16_t *rgb565, int openness)
{
    memset(rgb565, 0, (size_t)EYES_W * EYES_H * sizeof(*rgb565));
    if (openness <= 0) return;
    const float open = openness >= 1000 ? 1.0f : openness / 1000.0f;
    for (int q = 0; q < COLUMNS; ++q) build_column(&columns[q], FIRST_COLUMN + q, open);
    for (int y = 0; y < EYES_H; ++y) draw_row(rgb565 + y * EYES_W, y, open);
}

/* 0..1000 along a curve that starts and ends gently. */
static int eased(uint32_t elapsed_ms, uint32_t length_ms)
{
    if (elapsed_ms >= length_ms) return 1000;
    const float t = (float)elapsed_ms / (float)length_ms;
    return (int)(t * t * (3.0f - 2.0f * t) * 1000.0f + 0.5f);
}

/* One blink per period, at a place in it that looks random but follows from the period's number. */
static int looking(uint32_t elapsed_ms)
{
    if (elapsed_ms < BLINK_FIRST_MS) return 1000;
    const uint32_t since_ms = elapsed_ms - BLINK_FIRST_MS;
    const uint32_t period = since_ms / BLINK_PERIOD_MS;
    const uint32_t start_ms = ((period * 2654435761u) >> 16) % BLINK_JITTER_MS;
    const uint32_t in_period_ms = since_ms % BLINK_PERIOD_MS;
    if (in_period_ms < start_ms) return 1000;
    const uint32_t blink_ms = in_period_ms - start_ms;
    if (blink_ms < BLINK_DOWN_MS) return 1000 - eased(blink_ms, BLINK_DOWN_MS);
    return eased(blink_ms - BLINK_DOWN_MS, BLINK_UP_MS);
}

int eyes_openness(eyes_phase_t phase, uint32_t elapsed_ms)
{
    switch (phase) {
    case EYES_OPENING: return eased(elapsed_ms, EYES_OPENING_MS);
    case EYES_CLOSING: return 1000 - eased(elapsed_ms, EYES_CLOSING_MS);
    default: return looking(elapsed_ms);
    }
}
