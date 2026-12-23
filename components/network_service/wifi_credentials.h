// Modified from the Waveshare factory application; see NOTICE.
#pragma once
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    char ssid[33];
    char password[65];
} wifi_credentials_t;

bool wifi_credentials_valid(const wifi_credentials_t *credentials);

#ifdef __cplusplus
}
#endif
