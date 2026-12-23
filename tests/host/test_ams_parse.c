#include "ams_parse.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); exit(1); } } while (0)

static bool feed(ams_track_t *track, uint8_t entity, uint8_t attribute, const char *value)
{
    /* A block of the exact size lets the sanitizer see a read past the end. */
    const size_t size = strlen(value) + 3;
    uint8_t *message = malloc(size);
    CHECK(message);
    message[0] = entity; message[1] = attribute; message[2] = 0;
    memcpy(message + 3, value, size - 3);
    const bool used = ams_parse_update(message, size, track);
    free(message);
    return used;
}

int main(void)
{
    ams_track_t track = {0};
    CHECK(feed(&track, 2, 2, "Za\xC5\xBC\xC3\xB3\xC5\x82\xC4\x87"));
    CHECK(strcmp(track.title, "Za\xC5\xBC\xC3\xB3\xC5\x82\xC4\x87") == 0);
    CHECK(feed(&track, 2, 0, "Artist") && strcmp(track.artist, "Artist") == 0);
    CHECK(feed(&track, 0, 1, "1,1.0,12.5") && track.playing);
    CHECK(feed(&track, 0, 1, "0,0.0,12.5") && !track.playing);
    CHECK(feed(&track, 0, 1, "1,1.0,0") && feed(&track, 0, 1, "") && !track.playing);

    /* Messages of no use change nothing. */
    const ams_track_t before = track;
    CHECK(!feed(&track, 0, 0, "Player") && !feed(&track, 1, 0, "2") && !feed(&track, 2, 3, "180.0"));
    CHECK(!ams_parse_update((const uint8_t *)"\2\2", 2, &track) && !ams_parse_update(NULL, 0, &track));
    CHECK(memcmp(&before, &track, sizeof(track)) == 0);

    /* The phone may cut a character; bytes that are no UTF-8 and control characters do not reach the screen. */
    CHECK(feed(&track, 2, 2, "ab\xC5") && strcmp(track.title, "ab") == 0);
    CHECK(feed(&track, 2, 2, "a\xFF\x80" "b\nc") && strcmp(track.title, "ab c") == 0);
    CHECK(feed(&track, 2, 2, "a\xC0\x8A\xE0\x80\x8A\xF0\x80\x80\x8A" "b") && strcmp(track.title, "ab") == 0);
    CHECK(feed(&track, 2, 2, "") && track.title[0] == 0);

    /* Long texts end at a whole character inside the buffer. */
    char text[400] = "x";
    for (int i = 0; i < 120; ++i) strcat(text, "\xE2\x82\xAC");
    CHECK(feed(&track, 2, 2, text));
    CHECK(strlen(track.title) < sizeof(track.title) && strlen(track.title) % 3 == 1);
    CHECK(strncmp(track.title, text, strlen(track.title)) == 0);
    puts("ams_parse: OK");
    return 0;
}
