/* The port's own tracks: made by tools/tracks from plans, pictures and models written for them, kept packed in the
   program (assets/tracks). Their parts are the game's own files (original.c puts them in a wad); this unpacks them. */
#include <SDL3/SDL.h>
#include <stdio.h>
#include <string.h>

#include "newtracks.h"
#include "trackdata.h"

char *stbi_zlib_decode_malloc(const char *buffer, int len, int *outlen); /* (stb_image, in the program: hdtex.c) */
int stbi_zlib_decode_buffer(char *obuffer, int olen, const char *ibuffer, int ilen);

#define MAX_TRACKS 16

static NewTrack tracks[MAX_TRACKS];
static int trackCount = -1;

static uint32_t Le32(const uint8_t *p)
{
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

static int Unpack(NewTrack *t, const uint8_t *data, size_t size)
{
    size_t length, at = TRACK_PARTS * 4;
    int i;

    if (size < 12 || memcmp(data, "XLT1", 4) || Le32(data + 8) + 12 > size) {
        return 0;
    }
    length = Le32(data + 4);
    if (length < at || !(t->file = SDL_malloc(length)) ||
        stbi_zlib_decode_buffer((char *)t->file, (int)length, (const char *)data + 12, (int)Le32(data + 8)) != (int)length) {
        SDL_free(t->file);
        t->file = NULL;
        return 0;
    }
    for (i = 0; i < TRACK_PARTS; i++) {
        t->sizes[i] = Le32(t->file + i * 4);
        t->parts[i] = t->file + at;
        at += (t->sizes[i] + 3) & ~(size_t)3;
        if (at > length) {
            SDL_free(t->file);
            t->file = NULL;
            return 0;
        }
    }
    data = t->parts[TRACK_INFO];
    SDL_strlcpy(t->name, (const char *)data, sizeof(t->name));
    SDL_strlcpy(t->model, (const char *)data + 32, sizeof(t->model));
    t->shipClass = (int32_t)Le32(data + 48);
    t->startLine = (int32_t)Le32(data + 52);
    t->skyY = (int32_t)Le32(data + 56);
    t->pit[0] = (int32_t)Le32(data + 60);
    t->pit[1] = (int32_t)Le32(data + 64);
    t->weather = (int32_t)Le32(data + 68);
    t->order = (int32_t)Le32(data + 72);
    SDL_strlcpy(t->text, (const char *)data + 80, sizeof(t->text));
    return 1;
}

static void Add(const uint8_t *data, size_t size, const char *what)
{
    NewTrack t = {0};
    int i;

    if (trackCount >= MAX_TRACKS || !Unpack(&t, data, size)) {
        fprintf(stderr, "track %s cannot be read\n", what);
        return;
    }
    for (i = trackCount++; i > 0 && tracks[i - 1].order > t.order; i--) {
        tracks[i] = tracks[i - 1];
    }
    tracks[i] = t;
}

int NewTrackCount(void)
{
    const char *one = SDL_getenv("WIPEOUT_TRACK_FILE");
    char what[32];
    int i;

    if (trackCount >= 0) {
        return trackCount;
    }
    trackCount = 0;
    /* Keep the same menu as the console in lockstep comparisons. Every
       consumer (guest list, model loader and menu count) must agree. */
    if (SDL_getenv("WIPEOUT_TRACE") && !(one && one[0])) {
        return 0;
    }
    if (one && one[0]) {
        /* (tools/tracks: a track being made, tried without building the program again) */
        size_t size;
        uint8_t *data = SDL_LoadFile(one, &size);

        if (data) {
            Add(data, size, one);
        }
        SDL_free(data);
        return trackCount;
    }
    for (i = 0; i < portTrackDataCount; i++) {
        SDL_snprintf(what, sizeof(what), "%d of the program's", i);
        Add(portTrackData[i].data, portTrackData[i].size, what);
    }
    return trackCount;
}

const NewTrack *NewTrackOf(int index)
{
    return index >= 0 && index < NewTrackCount() ? &tracks[index] : NULL;
}
