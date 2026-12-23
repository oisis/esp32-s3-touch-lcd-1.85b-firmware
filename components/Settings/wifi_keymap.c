#include "wifi_keymap.h"
#include <ctype.h>
#include <string.h>

#define SPACER " " /* "" would terminate the map */

#define LETTER_MAP(q, w, e, r, t, y, u, i, o, p, a, s, d, f, g, h, j, k, l, z, x, c, v, b, n, m) \
    {                                                                                          \
        SPACER, "Cancel", "Connect", SPACER, "\n",                                             \
        q, w, e, r, t, y, u, i, o, p, "\n",                                                    \
        SPACER, a, s, d, f, g, h, j, k, l, SPACER, "\n",                                       \
        SPACER, z, x, c, v, b, n, m, SPACER, "\n",                                             \
        SPACER, "Shift", "123", "space", WIFI_KEYMAP_LABEL_BACKSPACE, SPACER, ""               \
    }

static const char *const lower_map[] = LETTER_MAP(
    "q", "w", "e", "r", "t", "y", "u", "i", "o", "p",
    "a", "s", "d", "f", "g", "h", "j", "k", "l",
    "z", "x", "c", "v", "b", "n", "m");

static const char *const upper_map[] = LETTER_MAP(
    "Q", "W", "E", "R", "T", "Y", "U", "I", "O", "P",
    "A", "S", "D", "F", "G", "H", "J", "K", "L",
    "Z", "X", "C", "V", "B", "N", "M");

static const char *const digits_map[] = {
    SPACER, "Cancel", "Connect", SPACER, "\n",
    "1", "2", "3", "4", "5", "6", "7", "8", "9", "0", "\n",
    SPACER, "-", "/", ":", ";", "(", ")", "$", "&", "@", SPACER, "\n",
    SPACER, ".", ",", "?", "!", "'", "\"", "_", SPACER, "\n",
    SPACER, "#+=", "abc", "space", WIFI_KEYMAP_LABEL_BACKSPACE, SPACER, ""
};

static const char *const symbols_map[] = {
    SPACER, "Cancel", "Connect", SPACER, "\n",
    "[", "]", "{", "}", "#", "%", "^", "*", "+", "=", "\n",
    SPACER, "\\", "|", "~", "<", ">", "`", "$", "&", "@", SPACER, "\n",
    SPACER, ".", ",", "?", "!", "'", "\"", "_", SPACER, "\n",
    SPACER, "123", "abc", "space", WIFI_KEYMAP_LABEL_BACKSPACE, SPACER, ""
};

#define PAD(width) {WIFI_BUTTON_SPACER, width}
#define CH(width) {WIFI_BUTTON_CHAR, width}

/* Widths are per row: each row is as wide as the circle allows at its height. */
static const wifi_button_t buttons[WIFI_KEYMAP_BUTTONS] = {
    PAD(1), {WIFI_BUTTON_CANCEL, 7}, {WIFI_BUTTON_CONNECT, 7}, PAD(1),
    CH(1), CH(1), CH(1), CH(1), CH(1), CH(1), CH(1), CH(1), CH(1), CH(1),
    PAD(1), CH(15), CH(15), CH(15), CH(15), CH(15), CH(15), CH(15), CH(15), CH(15), PAD(1),
    PAD(3), CH(5), CH(5), CH(5), CH(5), CH(5), CH(5), CH(5), PAD(3),
    PAD(11), {WIFI_BUTTON_SHIFT, 6}, {WIFI_BUTTON_LAYER, 6}, {WIFI_BUTTON_SPACE, 11},
    {WIFI_BUTTON_BACKSPACE, 6}, PAD(11),
};

static const uint8_t row_lengths[WIFI_KEYMAP_ROWS] = {4, 10, 11, 9, 6};

const char *const *wifi_keymap_map(wifi_layer_t layer)
{
    switch (layer) {
    case WIFI_LAYER_UPPER: return upper_map;
    case WIFI_LAYER_DIGITS: return digits_map;
    case WIFI_LAYER_SYMBOLS: return symbols_map;
    default: return lower_map;
    }
}

const wifi_button_t *wifi_keymap_button(uint32_t index)
{
    return index < WIFI_KEYMAP_BUTTONS ? &buttons[index] : NULL;
}

/* Same integer arithmetic as update_map() in LVGL 9.5 lv_buttonmatrix.c. */
bool wifi_keymap_button_rect(uint32_t index, wifi_key_rect_t *out)
{
    if (index >= WIFI_KEYMAP_BUTTONS || !out) return false;

    int row = 0;
    uint32_t first = 0;
    while (index >= first + row_lengths[row]) first += row_lengths[row++];

    int units = 0, units_before = 0;
    for (uint32_t i = first; i < first + row_lengths[row]; ++i) {
        if (i < index) units_before += buttons[i].width;
        units += buttons[i].width;
    }

    const int column = (int)(index - first);
    const int width = WIFI_KEYMAP_WIDTH - 2 * WIFI_KEYMAP_PAD - WIFI_KEYMAP_PAD_COLUMN * (row_lengths[row] - 1);
    const int height = WIFI_KEYMAP_HEIGHT - 2 * WIFI_KEYMAP_PAD - WIFI_KEYMAP_PAD_ROW * (WIFI_KEYMAP_ROWS - 1);
    const int left = WIFI_KEYMAP_X + WIFI_KEYMAP_PAD + column * WIFI_KEYMAP_PAD_COLUMN;
    const int top = WIFI_KEYMAP_Y + WIFI_KEYMAP_PAD + row * WIFI_KEYMAP_PAD_ROW;

    out->x1 = left + width * units_before / units;
    out->x2 = left + width * (units_before + buttons[index].width) / units - 1;
    out->y1 = top + height * row / WIFI_KEYMAP_ROWS;
    out->y2 = top + height * (row + 1) / WIFI_KEYMAP_ROWS - 1;
    return true;
}

static void press_shift(wifi_keymap_state_t *state)
{
    switch (state->layer) {
    case WIFI_LAYER_LOWER:
        state->layer = WIFI_LAYER_UPPER;
        state->caps_lock = false;
        break;
    case WIFI_LAYER_UPPER:
        if (state->caps_lock) state->layer = WIFI_LAYER_LOWER;
        state->caps_lock = !state->caps_lock;
        break;
    case WIFI_LAYER_DIGITS:
        state->layer = WIFI_LAYER_SYMBOLS;
        break;
    default:
        state->layer = WIFI_LAYER_DIGITS;
        break;
    }
}

static void press_layer(wifi_keymap_state_t *state)
{
    const bool letters = state->layer == WIFI_LAYER_LOWER || state->layer == WIFI_LAYER_UPPER;
    state->layer = letters ? WIFI_LAYER_DIGITS : WIFI_LAYER_LOWER;
    state->caps_lock = false;
}

static wifi_key_t type_character(wifi_keymap_state_t *state, char character)
{
    if (state->layer == WIFI_LAYER_UPPER && !state->caps_lock) state->layer = WIFI_LAYER_LOWER;
    return (wifi_key_t){WIFI_KEY_CHAR, character};
}

/* The map also holds "\n" entries, which button indices do not count. */
static const char *label(wifi_layer_t layer, uint32_t index)
{
    const char *const *entry = wifi_keymap_map(layer);
    for (;; ++entry) {
        if (strcmp(*entry, "\n") == 0) continue;
        if (index-- == 0) return *entry;
    }
}

wifi_key_t wifi_keymap_press(wifi_keymap_state_t *state, uint32_t index)
{
    wifi_key_t key = {WIFI_KEY_NONE, 0};
    const wifi_button_t *button = wifi_keymap_button(index);
    if (!state || !button) return key;

    switch (button->kind) {
    case WIFI_BUTTON_CHAR: return type_character(state, label(state->layer, index)[0]);
    case WIFI_BUTTON_SPACE: return type_character(state, ' ');
    case WIFI_BUTTON_BACKSPACE: key.action = WIFI_KEY_BACKSPACE; break;
    case WIFI_BUTTON_CANCEL: key.action = WIFI_KEY_CANCEL; break;
    case WIFI_BUTTON_CONNECT: key.action = WIFI_KEY_CONNECT; break;
    case WIFI_BUTTON_SHIFT: press_shift(state); break;
    case WIFI_BUTTON_LAYER: press_layer(state); break;
    case WIFI_BUTTON_SPACER: break;
    }
    return key;
}

/* Volatile writes, so that the compiler cannot drop them. */
static void erase(volatile char *text, size_t length)
{
    while (length--) *text++ = 0;
}

bool wifi_password_append(wifi_password_t *password, char character)
{
    if (!password || password->length >= WIFI_PASSWORD_MAX) return false;
    if (character < ' ' || character > '~') return false;
    password->text[password->length++] = character;
    password->text[password->length] = 0;
    return true;
}

void wifi_password_backspace(wifi_password_t *password)
{
    if (!password || !password->length) return;
    erase(&password->text[--password->length], 1);
}

void wifi_password_wipe(wifi_password_t *password)
{
    if (!password) return;
    erase(password->text, sizeof(password->text));
    password->length = 0;
}

bool wifi_password_valid(const wifi_password_t *password, bool empty_is_open)
{
    if (!password) return false;
    const size_t length = password->length;
    if (length == 0) return empty_is_open;
    if (length >= 8 && length < WIFI_PASSWORD_MAX) return true;
    if (length != WIFI_PASSWORD_MAX) return false;
    for (size_t i = 0; i < length; ++i) {
        if (!isxdigit((unsigned char)password->text[i])) return false;
    }
    return true;
}
