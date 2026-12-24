// Dims the screen after 30 s without use and turns the backlight off after 60 s.
#pragma once
#include "esp_brookesia.hpp"

// Call once, with the display lock held.
bool screen_idle_start(esp_brookesia::systems::phone::Phone *phone);
