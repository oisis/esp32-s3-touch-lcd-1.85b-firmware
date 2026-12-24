// The place where the local AI is connected later.
#pragma once
#include "esp_err.h"
#include <cstddef>
#include <cstdint>

// Takes one finished dictation: mono PCM16 at rate samples per second.
// The samples live in RAM only and are wiped when the dictation screen closes, so they are
// valid for the duration of the call. Called on the recording worker; the screen waits for that
// worker when it closes, so a slow implementation must hand the audio over to its own task.
// Returns ESP_ERR_NOT_SUPPORTED while no AI is connected.
esp_err_t local_ai_process(const int16_t *samples, size_t count, uint32_t rate);
