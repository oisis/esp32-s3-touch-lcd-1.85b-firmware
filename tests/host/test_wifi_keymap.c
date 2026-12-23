#include "check.h"
#include "wifi_keymap.h"
#include <math.h>
#include <string.h>

#define CENTRE 180.0
#define RADIUS 180.0
#define MIN_MARGIN 2.0
#define MIN_LETTER_WIDTH 34
#define EXIT_GESTURE_Y 338

/* Distance from the circle to the outer edge of the farthest corner pixel. */
static double margin(const wifi_key_rect_t *r)
{
    const double dx = fmax(CENTRE - r->x1, r->x2 + 1 - CENTRE);
    const double dy = fmax(CENTRE - r->y1, r->y2 + 1 - CENTRE);
    return RADIUS - hypot(dx, dy);
}

static uint32_t find(wifi_button_kind_t kind)
{
    for (uint32_t i = 0; i < WIFI_KEYMAP_BUTTONS; ++i) {
        if (wifi_keymap_button(i)->kind == kind) return i;
    }
    CHECK(!"button kind not found");
    return 0;
}

static wifi_key_t press(wifi_keymap_state_t *state, wifi_button_kind_t kind)
{
    return wifi_keymap_press(state, find(kind));
}

static size_t button_count(const char *const *map)
{
    size_t count = 0;
    for (; **map; ++map) count += strcmp(*map, "\n") != 0;
    return count;
}

/* Geometry does not depend on the layer, so one pass covers all of them as
 * long as every layer has the same buttons and row breaks. */
static void test_geometry(void)
{
    double worst[WIFI_KEYMAP_ROWS];
    int narrowest[WIFI_KEYMAP_ROWS], row_y[WIFI_KEYMAP_ROWS];
    int row = -1;

    for (uint32_t i = 0; i < WIFI_KEYMAP_BUTTONS; ++i) {
        wifi_key_rect_t r;
        CHECK(wifi_keymap_button_rect(i, &r));
        CHECK(r.y1 >= 88 && r.y2 < EXIT_GESTURE_Y);
        if (row < 0 || r.y1 != row_y[row]) {
            row_y[++row] = r.y1;
            worst[row] = RADIUS;
            narrowest[row] = 1000;
        }
        const wifi_button_kind_t kind = wifi_keymap_button(i)->kind;
        if (kind == WIFI_BUTTON_SPACER) continue;
        const int width = r.x2 - r.x1 + 1;
        CHECK(margin(&r) >= MIN_MARGIN);
        if (kind == WIFI_BUTTON_CHAR) CHECK(width >= MIN_LETTER_WIDTH);
        worst[row] = fmin(worst[row], margin(&r));
        if (width < narrowest[row]) narrowest[row] = width;
    }
    CHECK(row == WIFI_KEYMAP_ROWS - 1);

    puts("row  y        narrowest key   min margin");
    for (int i = 0; i < WIFI_KEYMAP_ROWS; ++i) {
        printf("%d    %d-%d  %3d px %4.1f mm  %.2f px\n", i + 1, row_y[i],
               row_y[i] + WIFI_KEYMAP_HEIGHT / WIFI_KEYMAP_ROWS - 1,
               narrowest[i], narrowest[i] * 47.0 / 360.0, worst[i]);
    }

    wifi_key_rect_t r;
    CHECK(!wifi_keymap_button_rect(WIFI_KEYMAP_BUTTONS, &r));
    CHECK(!wifi_keymap_button_rect(0, NULL));
}

static void test_layers(void)
{
    bool reachable[128] = {false};

    for (int layer = 0; layer < WIFI_LAYER_COUNT; ++layer) {
        const char *const *map = wifi_keymap_map((wifi_layer_t)layer);
        const char *const *reference = wifi_keymap_map(WIFI_LAYER_LOWER);
        CHECK(button_count(map) == WIFI_KEYMAP_BUTTONS);
        size_t i = 0;
        for (; *reference[i]; ++i) CHECK((strcmp(map[i], "\n") == 0) == (strcmp(reference[i], "\n") == 0));
        CHECK(!*map[i]);

        for (uint32_t index = 0; index < WIFI_KEYMAP_BUTTONS; ++index) {
            wifi_keymap_state_t state = {(wifi_layer_t)layer, false};
            const wifi_key_t key = wifi_keymap_press(&state, index);
            if (key.action == WIFI_KEY_CHAR) reachable[(unsigned char)key.character] = true;
            if (wifi_keymap_button(index)->kind == WIFI_BUTTON_SPACER) {
                CHECK(key.action == WIFI_KEY_NONE && state.layer == (wifi_layer_t)layer);
            }
        }
    }
    for (int c = 32; c <= 126; ++c) CHECK(reachable[c]);

    wifi_keymap_state_t state = {0};
    CHECK(wifi_keymap_press(&state, WIFI_KEYMAP_BUTTONS).action == WIFI_KEY_NONE);
    CHECK(wifi_keymap_press(&state, UINT32_MAX).action == WIFI_KEY_NONE);
    CHECK(wifi_keymap_press(NULL, 0).action == WIFI_KEY_NONE);
    CHECK(wifi_keymap_button(WIFI_KEYMAP_BUTTONS) == NULL);
    CHECK(press(&state, WIFI_BUTTON_BACKSPACE).action == WIFI_KEY_BACKSPACE);
    CHECK(press(&state, WIFI_BUTTON_CANCEL).action == WIFI_KEY_CANCEL);
    CHECK(press(&state, WIFI_BUTTON_CONNECT).action == WIFI_KEY_CONNECT);
}

static void test_shift(void)
{
    wifi_keymap_state_t state = {0};

    /* one-shot */
    press(&state, WIFI_BUTTON_SHIFT);
    CHECK(state.layer == WIFI_LAYER_UPPER && !state.caps_lock);
    press(&state, WIFI_BUTTON_BACKSPACE);
    CHECK(state.layer == WIFI_LAYER_UPPER);
    CHECK(press(&state, WIFI_BUTTON_CHAR).character == 'Q');
    CHECK(state.layer == WIFI_LAYER_LOWER);
    CHECK(press(&state, WIFI_BUTTON_CHAR).character == 'q');

    press(&state, WIFI_BUTTON_SHIFT);
    CHECK(press(&state, WIFI_BUTTON_SPACE).character == ' ');
    CHECK(state.layer == WIFI_LAYER_LOWER);

    /* locked, then off */
    press(&state, WIFI_BUTTON_SHIFT);
    press(&state, WIFI_BUTTON_SHIFT);
    CHECK(state.layer == WIFI_LAYER_UPPER && state.caps_lock);
    press(&state, WIFI_BUTTON_CHAR);
    CHECK(press(&state, WIFI_BUTTON_CHAR).character == 'Q');
    press(&state, WIFI_BUTTON_SHIFT);
    CHECK(state.layer == WIFI_LAYER_LOWER && !state.caps_lock);

    /* symbol layers */
    press(&state, WIFI_BUTTON_LAYER);
    CHECK(state.layer == WIFI_LAYER_DIGITS);
    CHECK(press(&state, WIFI_BUTTON_CHAR).character == '1');
    press(&state, WIFI_BUTTON_SHIFT);
    CHECK(state.layer == WIFI_LAYER_SYMBOLS);
    press(&state, WIFI_BUTTON_SHIFT);
    CHECK(state.layer == WIFI_LAYER_DIGITS);
    press(&state, WIFI_BUTTON_LAYER);
    CHECK(state.layer == WIFI_LAYER_LOWER);
}

static void fill(wifi_password_t *password, size_t length, char character)
{
    wifi_password_wipe(password);
    for (size_t i = 0; i < length; ++i) CHECK(wifi_password_append(password, character));
}

static void test_password(void)
{
    wifi_password_t password = {0};

    CHECK(wifi_password_valid(&password, true));
    CHECK(!wifi_password_valid(&password, false));
    wifi_password_backspace(&password);
    CHECK(password.length == 0);

    fill(&password, 7, 'x');
    CHECK(!wifi_password_valid(&password, true));
    fill(&password, 8, 'x');
    CHECK(wifi_password_valid(&password, false));
    fill(&password, 63, 'x');
    CHECK(wifi_password_valid(&password, false));
    fill(&password, 64, 'x');
    CHECK(!wifi_password_valid(&password, false));
    fill(&password, 64, 'F');
    CHECK(wifi_password_valid(&password, false));
    CHECK(!wifi_password_append(&password, 'a'));
    CHECK(password.length == 64 && strlen(password.text) == 64);

    wifi_password_backspace(&password);
    CHECK(password.length == 63 && password.text[63] == 0);
    CHECK(!wifi_password_append(&password, '\n'));
    CHECK(!wifi_password_append(&password, 127));
    CHECK(!wifi_password_append(&password, (char)0xC5));

    wifi_password_wipe(&password);
    CHECK(password.length == 0);
    for (size_t i = 0; i < sizeof(password.text); ++i) CHECK(password.text[i] == 0);
}

int main(void)
{
    test_geometry();
    test_layers();
    test_shift();
    test_password();
    puts("wifi_keymap: OK");
    return 0;
}
