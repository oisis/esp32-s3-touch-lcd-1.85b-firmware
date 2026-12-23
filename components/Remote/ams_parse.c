#include "ams_parse.h"
#include <string.h>

/* Copies UTF-8 text that is not terminated. A character cut at the end is dropped, and so are
   control characters written with more bytes than they need. */
static void copy_text(char *out, size_t out_size, const uint8_t *text, size_t size)
{
    size_t used = 0;
    for (size_t i = 0; i < size;) {
        const uint8_t lead = text[i];
        const size_t length = lead < 0x80 ? 1 : lead < 0xc2 ? 0 : (lead >> 5) == 6 ? 2 : (lead >> 4) == 14 ? 3 : (lead >> 3) == 30 ? 4 : 0;
        bool whole = length != 0 && i + length <= size;
        for (size_t k = 1; whole && k < length; ++k) whole = (text[i + k] >> 6) == 2;
        if (whole && ((lead == 0xe0 && text[i + 1] < 0xa0) || (lead == 0xf0 && text[i + 1] < 0x90))) whole = false;
        if (!whole) { ++i; continue; }
        if (used + length >= out_size) break;
        if (lead < 0x20 || lead == 0x7f) out[used++] = ' ';
        else { memcpy(out + used, text + i, length); used += length; }
        i += length;
    }
    out[used] = 0;
}

bool ams_parse_update(const uint8_t *data, size_t size, ams_track_t *track)
{
    /* Entity, attribute, flags, then the value. */
    if (size < 3) return false;
    const uint8_t entity = data[0], attribute = data[1];
    const uint8_t *value = data + 3;
    size -= 3;
    if (entity == AMS_ENTITY_PLAYER && attribute == AMS_PLAYER_PLAYBACK) {
        /* "state,rate,elapsed"; without a player the value is empty. State 1 is playing. */
        track->playing = size > 0 && value[0] == '1';
        return true;
    }
    if (entity == AMS_ENTITY_TRACK && attribute == AMS_TRACK_TITLE) {
        copy_text(track->title, sizeof(track->title), value, size);
        return true;
    }
    if (entity == AMS_ENTITY_TRACK && attribute == AMS_TRACK_ARTIST) {
        copy_text(track->artist, sizeof(track->artist), value, size);
        return true;
    }
    return false;
}
