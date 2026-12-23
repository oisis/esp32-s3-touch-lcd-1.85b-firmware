// Modified from the Waveshare factory application; see NOTICE.
/*
 * SPDX-FileCopyrightText: 2024-2025 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#pragma once

#include "systems/base/esp_brookesia_base_context.hpp"
#include "systems/phone/assets/esp_brookesia_phone_assets.h"
#include "lvgl.h"
#include "ui_fonts.h"
namespace esp_brookesia::systems::phone {

constexpr uint32_t STYLESHEET_360_360_DARK_CORE_DISPLAY_BG_COLOR = 0x1A1A1A;

constexpr base::Display::Data STYLESHEET_360_360_DARK_CORE_DISPLAY_DATA = {
    .background = {
        .color = gui::StyleColor::COLOR(STYLESHEET_360_360_DARK_CORE_DISPLAY_BG_COLOR),
        .wallpaper_image_resource = NULL,
    },
    .text = {
        .default_fonts_num = 7,
        .default_fonts = {
            gui::StyleFont::CUSTOM_SIZE(12, &ui_font_12),
            gui::StyleFont::CUSTOM_SIZE(14, &ui_font_14),
            gui::StyleFont::CUSTOM_SIZE(16, &ui_font_16),
            gui::StyleFont::CUSTOM_SIZE(18, &ui_font_18),
            gui::StyleFont::CUSTOM_SIZE(20, &ui_font_20),
            gui::StyleFont::CUSTOM_SIZE(22, &ui_font_22),
            gui::StyleFont::CUSTOM_SIZE(24, &ui_font_24),
        },
    },
    .container = {
        .styles = {
            { .outline_width = 1, .outline_color = gui::StyleColor::COLOR(0xeb3b5a), },
            { .outline_width = 2, .outline_color = gui::StyleColor::COLOR(0xfa8231), },
            { .outline_width = 1, .outline_color = gui::StyleColor::COLOR(0xf7b731), },
            { .outline_width = 2, .outline_color = gui::StyleColor::COLOR(0x20bf6b), },
            { .outline_width = 1, .outline_color = gui::StyleColor::COLOR(0x0fb9b1), },
            { .outline_width = 2, .outline_color = gui::StyleColor::COLOR(0x2d98da), },
        },
    },
};

constexpr base::Manager::Data STYLESHEET_360_360_DARK_CORE_MANAGER_DATA = {
    .app = {
        .max_running_num = 2,
    },
    .flags = {
        .enable_app_save_snapshot = 0,
    },
};

constexpr const char *STYLESHEET_360_360_DARK_CORE_INFO_DATA_NAME = "Default Dark";

constexpr base::Context::Data STYLESHEET_360_360_DARK_CORE_DATA = {
    .name = STYLESHEET_360_360_DARK_CORE_INFO_DATA_NAME,
    .screen_size = gui::StyleSize::RECT(360, 360),
    .display = STYLESHEET_360_360_DARK_CORE_DISPLAY_DATA,
    .manager = STYLESHEET_360_360_DARK_CORE_MANAGER_DATA,
};

} // namespace esp_brookesia::systems::phone
