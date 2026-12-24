#include "ui_fonts.h"

#include <stddef.h>
#include <string.h>

#define LONGEST_WORD 64

static int32_t width_of(const char *line, const lv_font_t *font)
{
    lv_point_t size;
    lv_text_get_size(&size, line, font, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
    return size.x;
}

static bool fits(const char *text, const lv_font_t *font, int32_t width, int lines)
{
    if (lines == 1) return width_of(text, font) <= width;
    /* A word wider than the label would be broken in the middle. */
    for (const char *word = text + strspn(text, " \n"); *word;) {
        const size_t length = strcspn(word, " \n");
        char copy[LONGEST_WORD];
        if (length >= sizeof(copy)) return false;
        memcpy(copy, word, length);
        copy[length] = 0;
        if (width_of(copy, font) > width) return false;
        word += length;
        word += strspn(word, " \n");
    }
    lv_point_t size;
    lv_text_get_size(&size, text, font, 0, 0, width, LV_TEXT_FLAG_NONE);
    return size.y <= lines * lv_font_get_line_height(font);
}

const lv_font_t *ui_font_fitting(const char *text, int32_t width, int lines)
{
    static const lv_font_t *const fonts[] = {&ui_font_20, &ui_font_18, &ui_font_16, &ui_font_14};
    for (size_t i = 0; i < sizeof(fonts) / sizeof(fonts[0]); ++i)
        if (fits(text, fonts[i], width, lines)) return fonts[i];
    return &ui_font_12;
}

const lv_font_t *ui_font_names(void)
{
    static lv_font_t latin, ascii;
    if (!latin.fallback) {
        ascii = lv_font_montserrat_20;
        ascii.fallback = &lv_font_source_han_sans_sc_16_cjk;
        latin = ui_font_20;
        latin.fallback = &ascii;
    }
    return &latin;
}
