/*
 * On-screen Wi-Fi password keyboard as data, for one lv_buttonmatrix on the
 * round 360x360 display, plus the buffer the password is typed into.
 */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* The matrix must be placed exactly here, with no border and these paddings;
 * otherwise key corners leave the round screen. Keys touch each other, so the
 * visible separation has to come from the item style. */
#define WIFI_KEYMAP_X 8
#define WIFI_KEYMAP_Y 88
#define WIFI_KEYMAP_WIDTH 344
#define WIFI_KEYMAP_HEIGHT 240
#define WIFI_KEYMAP_PAD 0        /* around the buttons */
#define WIFI_KEYMAP_PAD_ROW 0
#define WIFI_KEYMAP_PAD_COLUMN 0

#define WIFI_KEYMAP_ROWS 5
#define WIFI_KEYMAP_BUTTONS 40   /* hidden spacers included, same on every layer */

#define WIFI_KEYMAP_LABEL_BACKSPACE "\xEF\x95\x9A" /* LV_SYMBOL_BACKSPACE */

typedef enum {
    WIFI_LAYER_LOWER,
    WIFI_LAYER_UPPER,
    WIFI_LAYER_DIGITS,
    WIFI_LAYER_SYMBOLS,
    WIFI_LAYER_COUNT,
} wifi_layer_t;

/* Zero-initialised state is the starting one: abc, Shift off. */
typedef struct {
    wifi_layer_t layer;
    bool caps_lock; /* only meaningful on WIFI_LAYER_UPPER */
} wifi_keymap_state_t;

typedef enum {
    WIFI_KEY_NONE, /* includes Shift and layer switch: compare state.layer */
    WIFI_KEY_CHAR,
    WIFI_KEY_BACKSPACE,
    WIFI_KEY_CANCEL,
    WIFI_KEY_CONNECT,
} wifi_key_action_t;

typedef struct {
    wifi_key_action_t action;
    char character; /* set for WIFI_KEY_CHAR only */
} wifi_key_t;

typedef enum {
    WIFI_BUTTON_SPACER, /* to be hidden */
    WIFI_BUTTON_CHAR,
    WIFI_BUTTON_SPACE,
    WIFI_BUTTON_BACKSPACE,
    WIFI_BUTTON_CANCEL,
    WIFI_BUTTON_CONNECT,
    WIFI_BUTTON_SHIFT,
    WIFI_BUTTON_LAYER,
} wifi_button_kind_t;

typedef struct {
    wifi_button_kind_t kind;
    uint8_t width; /* lv_buttonmatrix relative width, 1-15 */
} wifi_button_t;

/* Screen coordinates, both ends inclusive (as lv_area_t). */
typedef struct {
    int x1, y1, x2, y2;
} wifi_key_rect_t;

/* lv_buttonmatrix map: rows separated by "\n", terminated by "". */
const char *const *wifi_keymap_map(wifi_layer_t layer);
/* NULL for an index out of range. */
const wifi_button_t *wifi_keymap_button(uint32_t index);
bool wifi_keymap_button_rect(uint32_t index, wifi_key_rect_t *out);
wifi_key_t wifi_keymap_press(wifi_keymap_state_t *state, uint32_t index);

#define WIFI_PASSWORD_MAX 64

/* Zero-initialise before use and wipe when done. */
typedef struct {
    char text[WIFI_PASSWORD_MAX + 1];
    size_t length;
} wifi_password_t;

/* Refuses non-printable characters and a full buffer. */
bool wifi_password_append(wifi_password_t *password, char character);
void wifi_password_backspace(wifi_password_t *password);
void wifi_password_wipe(wifi_password_t *password);
/* empty_is_open: whether an empty password is acceptable (open network). */
bool wifi_password_valid(const wifi_password_t *password, bool empty_is_open);

#ifdef __cplusplus
}
#endif
