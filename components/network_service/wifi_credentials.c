// Modified from the Waveshare factory application; see NOTICE.
#include "wifi_credentials.h"
#include <ctype.h>
#include <string.h>

bool wifi_credentials_valid(const wifi_credentials_t *c)
{
    if (!c || !memchr(c->ssid,0,sizeof(c->ssid)) || !memchr(c->password,0,sizeof(c->password))) return false;
    size_t ssid_len=strlen(c->ssid), pass_len=strlen(c->password);
    if (!ssid_len || ssid_len>32) return false;
    if (pass_len==0 || (pass_len>=8 && pass_len<=63)) return true;
    if (pass_len!=64) return false;
    for (size_t i=0;i<64;++i) if (!isxdigit((unsigned char)c->password[i])) return false;
    return true;
}
