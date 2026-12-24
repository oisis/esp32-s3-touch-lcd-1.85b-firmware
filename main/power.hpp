// Power: the CPU clock follows the load, light sleep waits for permission, and switching off.
#pragma once
#include "esp_err.h"
#include "esp_brookesia.hpp"

// Call once. On failure the clock stays fixed.
esp_err_t power_start();
// Call from one task. Light sleep also needs every driver's lock to be free.
void power_allow_light_sleep(bool allow);
// Closes the apps, stops the radios and switches the board off. LVGL task; does not return.
void power_off(esp_brookesia::systems::phone::Phone *phone);
