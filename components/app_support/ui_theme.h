// The light and the dark theme: every colour of a screen is a pair, read when the screen is built.
#pragma once
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Call once at boot, before any screen is built. */
void ui_theme_set_dark(bool dark);
bool ui_theme_dark(void);

#ifdef __cplusplus
}

struct ThemeColor {
    uint32_t light, dark;
    operator uint32_t() const { return ui_theme_dark() ? dark : light; }
};

namespace ui_theme {
constexpr ThemeColor BACKGROUND{0xf3f6fb, 0x0f1524}, PANEL{0xffffff, 0x1d2638}, PANEL_PRESSED{0xe4ebf7, 0x2c3850};
constexpr ThemeColor INK{0x1d2b42, 0xe8edf7}, MUTED{0x78859a, 0x97a3b8}, TRACK{0xdfe6f2, 0x33405a};
constexpr ThemeColor ACCENT{0x376df6, 0x5585ff}, ACCENT_PRESSED{0x2555d5, 0x3f6ae0};
constexpr ThemeColor DANGER{0xc8372d, 0xe0574c}, DANGER_PRESSED{0x9f2820, 0xb83a30};
}
#endif
