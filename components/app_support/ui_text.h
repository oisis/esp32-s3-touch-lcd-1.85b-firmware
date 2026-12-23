// Texts of the user interface in six languages.
#pragma once

#ifdef __cplusplus
extern "C" {
#endif

/* The values are stored in the settings: add new languages at the end. */
typedef enum {
    UI_LANG_PL, UI_LANG_EN, UI_LANG_ES, UI_LANG_FR, UI_LANG_DE, UI_LANG_PT,
    UI_LANG_COUNT,
    UI_LANG_DEFAULT = UI_LANG_EN
} ui_lang_t;

typedef enum {
#define UI_TEXT(id, english, polish) TXT_##id,
#include "ui_text.def"
#undef UI_TEXT
    TXT_COUNT
} ui_text_id_t;

/* Call once at boot, before any text is read. An unknown language selects the default one. */
void ui_lang_set(ui_lang_t lang);
ui_lang_t ui_lang(void);

/* The returned strings live forever. An unknown ID gives an empty string. */
const char *tr(ui_text_id_t id);
const char *ui_text_in(ui_lang_t lang, ui_text_id_t id);

/* Writes the decimal separator of the current language into a formatted number, in place. */
char *ui_decimal(char *number);

#ifdef __cplusplus
}
#endif
