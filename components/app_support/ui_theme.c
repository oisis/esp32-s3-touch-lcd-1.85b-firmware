#include "ui_theme.h"

static bool dark_theme;

void ui_theme_set_dark(bool dark)
{
    dark_theme = dark;
}

bool ui_theme_dark(void)
{
    return dark_theme;
}
