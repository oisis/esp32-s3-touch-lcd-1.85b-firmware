// Dimming, standby with its eyes, and what the BOOT button does; the rules are in standby_rules.h.
#pragma once
#include "esp_brookesia.hpp"

// Call once, with the display lock held, after the apps are installed.
bool standby_start(esp_brookesia::systems::phone::Phone *phone);
