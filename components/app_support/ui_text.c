#include "ui_text.h"

static const char *const texts[TXT_COUNT][UI_LANG_COUNT] = {
#define UI_TEXT(id, english, polish) [TXT_##id][UI_LANG_PL] = polish, [TXT_##id][UI_LANG_EN] = english,
#include "ui_text.def"
#undef UI_TEXT
#define UI_TEXT(id, text) [TXT_##id][UI_LANG_ES] = text,
#include "ui_text_es.def"
#undef UI_TEXT
#define UI_TEXT(id, text) [TXT_##id][UI_LANG_FR] = text,
#include "ui_text_fr.def"
#undef UI_TEXT
#define UI_TEXT(id, text) [TXT_##id][UI_LANG_DE] = text,
#include "ui_text_de.def"
#undef UI_TEXT
#define UI_TEXT(id, text) [TXT_##id][UI_LANG_PT] = text,
#include "ui_text_pt.def"
#undef UI_TEXT
};

/* A text missing from a translation stops the build here instead of the device later. */
enum {
#define UI_TEXT(id, text) + 1
    ES_TEXTS = 0
#include "ui_text_es.def"
    , FR_TEXTS = 0
#include "ui_text_fr.def"
    , DE_TEXTS = 0
#include "ui_text_de.def"
    , PT_TEXTS = 0
#include "ui_text_pt.def"
#undef UI_TEXT
};
_Static_assert(ES_TEXTS == (int)TXT_COUNT, "ui_text_es.def is incomplete");
_Static_assert(FR_TEXTS == (int)TXT_COUNT, "ui_text_fr.def is incomplete");
_Static_assert(DE_TEXTS == (int)TXT_COUNT, "ui_text_de.def is incomplete");
_Static_assert(PT_TEXTS == (int)TXT_COUNT, "ui_text_pt.def is incomplete");

static ui_lang_t current = UI_LANG_DEFAULT;

static ui_lang_t known_lang(ui_lang_t lang)
{
    return (unsigned)lang < UI_LANG_COUNT ? lang : UI_LANG_DEFAULT;
}

void ui_lang_set(ui_lang_t lang)
{
    current = known_lang(lang);
}

ui_lang_t ui_lang(void)
{
    return current;
}

const char *ui_text_in(ui_lang_t lang, ui_text_id_t id)
{
    if ((unsigned)id >= TXT_COUNT) return "";
    return texts[id][known_lang(lang)];
}

const char *tr(ui_text_id_t id)
{
    return ui_text_in(current, id);
}

char *ui_decimal(char *number)
{
    if (current == UI_LANG_EN) return number;
    for (char *c = number; *c; ++c) {
        if (*c == '.') *c = ',';
    }
    return number;
}
