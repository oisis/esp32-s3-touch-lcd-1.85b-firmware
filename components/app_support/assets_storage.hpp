// The "assets" SPIFFS partition, which holds the wallpaper photo.
#pragma once
#include <stddef.h>
#include "esp_err.h"

namespace assets_storage {
/* Mounts the partition at /assets, formatting it if needed. Safe to call again and from any task. */
esp_err_t mount();
bool exists(const char *path);
/* Writes a new file next to the old one and swaps them, so a power cut keeps one of the two. */
bool replace_file(const char *path, const void *bytes, size_t size);
/* Cleans up after an interrupted replace_file(). Call before reading the file. */
void recover(const char *path);
}
