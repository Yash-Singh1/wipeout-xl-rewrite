/* The port's own tracks: made by tools/tracks from plans, pictures and models written for them, kept packed in the
   program (assets/tracks). Their parts are the game's own files (original.c puts them in a wad); this unpacks them. */
#include <SDL3/SDL.h>
#include <stdio.h>
#include <string.h>

#include "folder.h"
#include "newtracks.h"
#include "settings.h"
#include "trackdata.h"

int stbi_zlib_decode_buffer(char *obuffer, int olen, const char *ibuffer, int ilen);

#define MAX_PACKED (16 * 1024 * 1024)
#define MAX_UNPACKED (32 * 1024 * 1024)

static NewTrack tracks[NEW_TRACK_LIMIT];
static int trackCount;
static int loaded;

static uint32_t Le32(const uint8_t *p)
{
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

static int Unpack(NewTrack *t, const uint8_t *data, size_t size)
{
    size_t length, at = TRACK_PARTS * 4;
    int i;

    t->dressed = size >= 4 && !memcmp(data, "XLD1", 4);
    if (size < 12 || (!t->dressed && memcmp(data, "XLT1", 4)) || size > MAX_PACKED || Le32(data + 8) != size - 12) {
        return 0;
    }
    length = Le32(data + 4);
    if (length < at || length % 4 || length > MAX_UNPACKED || !(t->file = SDL_malloc(length)) ||
        stbi_zlib_decode_buffer((char *)t->file, (int)length, (const char *)data + 12, (int)Le32(data + 8)) != (int)length) {
        SDL_free(t->file);
        t->file = NULL;
        return 0;
    }
    for (i = 0; i < TRACK_PARTS; i++) {
        t->sizes[i] = Le32(t->file + i * 4);
        t->parts[i] = t->file + at;
        if (t->sizes[i] > length - at) {
            return 0;
        }
        at += (t->sizes[i] + 3) & ~(size_t)3;
    }
    data = t->parts[TRACK_INFO];
    if (at != length || t->sizes[TRACK_INFO] != 128 ||
        !data[0] || !memchr(data, 0, 32) || !data[32] || !memchr(data + 32, 0, 16) || !memchr(data + 80, 0, 48)) {
        return 0;
    }
    SDL_strlcpy(t->name, (const char *)data, sizeof(t->name));
    SDL_strlcpy(t->model, (const char *)data + 32, sizeof(t->model));
    t->shipClass = (int32_t)Le32(data + 48);
    t->startLine = (int32_t)Le32(data + 52);
    t->skyY = (int32_t)Le32(data + 56);
    t->pit[0] = (int32_t)Le32(data + 60);
    t->pit[1] = (int32_t)Le32(data + 64);
    t->weather = (int32_t)Le32(data + 68);
    t->order = (int32_t)Le32(data + 72);
    t->openingView = Le32(data + 76);
    SDL_strlcpy(t->text, (const char *)data + 80, sizeof(t->text));
    return 1;
}

/* The menu models are concatenated and decoded together, even for tracks
   the player never chooses. Check that each is exactly one untextured mesh. */
static int MenuModel(const NewTrack *t)
{
    const uint8_t *p = t->parts[TRACK_MENU_MODEL];
    size_t size = t->sizes[TRACK_MENU_MODEL], at;
    unsigned vertices, faces, i, j;

    if (size < 144 || strncmp((const char *)p, t->model, 16)) return 0;
    vertices = p[16] * 256 + p[17];
    faces = p[32] * 256 + p[33];
    if (!vertices || vertices > 1000 || !faces || faces > 32767 || p[24] || p[25]) return 0;
    at = 144 + vertices * 8;
    for (i = 0; i < faces; i++) {
        unsigned kind, bytes, corners;
        if (at + 16 > size) return 0;
        kind = p[at] * 256 + p[at + 1];
        if (kind != 1 && kind != 3 && kind != 5 && kind != 7) return 0;
        corners = kind == 1 || kind == 5 ? 3 : 4;
        bytes = kind <= 3 ? 16 : 12 + corners * 4;
        for (j = 0; j < corners; j++) {
            size_t v = at + 4 + j * 2;
            if (p[v] * 256u + p[v + 1] >= vertices) return 0;
        }
        at += bytes;
    }
    return at == size;
}

static int Pictures(const uint8_t *p, size_t size)
{
    size_t count, at, i;
    if (size < 4) return 0;
    count = Le32(p);
    if (count > (size - 4) / 4) return 0;
    at = 4 + count * 4;
    for (i = 0; i < count; i++) {
        size_t bytes = Le32(p + 4 + i * 4);
        if (!bytes || bytes > size - at) return 0;
        at += bytes;
    }
    return at == size;
}

static int Valid(const NewTrack *t)
{
    size_t section = t->dressed ? 2 : 156, face = t->dressed ? DRESS_FACE_BYTES / 2 : 10;
    size_t sections = t->sizes[TRACK_TRS] / section;
    const uint8_t *p = t->parts[TRACK_MOTION];
    size_t size = t->sizes[TRACK_MOTION], at = 4, i;

    if (t->dressed && (t->sizes[TRACK_TRV] != DRESS_STAMP_BYTES || memcmp(t->parts[TRACK_TRV], DRESS_STAMP, 8))) return 0;
    if (!sections || sections > 32767 || t->sizes[TRACK_TRS] % section ||
        !t->sizes[TRACK_TRV] || t->sizes[TRACK_TRV] % 16 || !t->sizes[TRACK_TRF] ||
        t->sizes[TRACK_TRF] != face * t->sizes[TRACK_TEX] || t->sizes[TRACK_TEX] % 2 ||
        t->sizes[TRACK_CHECKPOINTS] != 36 || t->shipClass < 0 || t->shipClass > 3 ||
        t->weather < 0 || t->weather > 2 || (unsigned)t->startLine >= sections ||
        (unsigned)t->pit[0] >= sections || (unsigned)t->pit[1] >= sections ||
        size < 4 || Le32(p) > 128) return 0;
    for (i = 0; i < Le32(p); i++) {
        unsigned kind, keys, a, b, c;
        if (size - at < 72) return 0;
        kind = Le32(p + at + 16);
        a = Le32(p + at + 20);
        b = Le32(p + at + 24);
        c = Le32(p + at + 28);
        keys = Le32(p + at + 36);
        size_t stride = 32;
        if (kind == 6) {
            /* Flipbooks reuse a single texture rectangle in high VRAM. */
            unsigned w = c & 65535, h = c >> 16;
            if (!w || w > 64 || w % 2 || !h || h > 256 || keys < 2 || keys > 256 || b > 65535) return 0;
            stride = 2 * w * h;
            if (keys > (size - at - 72) / stride) return 0;
            unsigned dest = Le32(p + at + 40 + keys * stride);
            if ((dest & 65535) + w > 1024 || (dest >> 16) < 512 || (dest >> 16) + h > 1024) return 0;
        }
        if (kind < 1 || kind > 6 || keys > (size - at - 72) / stride ||
            (kind == 2 && keys < 2) || (kind == 3 && (!a || !b || a > INT32_MAX - b || b > INT32_MAX)) ||
            (kind >= 4 && (!b || b > INT32_MAX)) || (kind == 5 && !keys) ||
            (kind == 4 && ((c & 255) > (c >> 8) || (c >> 8) >= 16))) return 0;
        at += 72 + keys * stride;
    }
    return at == size && MenuModel(t) &&
           Pictures(t->parts[TRACK_LIBRARY], t->sizes[TRACK_LIBRARY]) &&
           Pictures(t->parts[TRACK_SCENE_TEXTURES], t->sizes[TRACK_SCENE_TEXTURES]) &&
           Pictures(t->parts[TRACK_SKY_TEXTURES], t->sizes[TRACK_SKY_TEXTURES]);
}

static void Add(const uint8_t *data, size_t size, const char *what, int bundled)
{
    NewTrack t = {0};
    int i;

    if (!Unpack(&t, data, size) || !Valid(&t)) {
        fprintf(stderr, "track %s: invalid XLT1 track or parts\n", what);
        SDL_free(t.file);
        return;
    }
    for (i = 0; i < trackCount; i++) {
        if (!SDL_strcasecmp(t.model, tracks[i].model)) {
            fprintf(stderr, "track %s: duplicate model id %s\n", what, t.model);
            SDL_free(t.file);
            return;
        }
    }
    if (bundled) {
        while (i && tracks[i - 1].order > t.order) {
            tracks[i] = tracks[i - 1];
            i--;
        }
    } else {
        fprintf(stderr, "track %s: loaded %s\n", what, t.name);
    }
    tracks[i] = t;
    trackCount++;
}

static void Load(const char *path)
{
    SDL_PathInfo info;
    size_t size;
    uint8_t *data;

    if (trackCount >= NEW_TRACK_LIMIT) {
        fprintf(stderr, "track %s: Concept limit of %d reached\n", path, NEW_TRACK_LIMIT);
        return;
    }
    if (!SDL_GetPathInfo(path, &info) || info.type != SDL_PATHTYPE_FILE || info.size > MAX_PACKED ||
        !(data = SDL_LoadFile(path, &size))) {
        fprintf(stderr, "track %s: unreadable or too large\n", path);
        return;
    }
    Add(data, size, path, 0);
    SDL_free(data);
}

static int SDLCALL ByName(const void *a, const void *b)
{
    return strcmp(*(const char *const *)a, *(const char *const *)b);
}

static void Installed(void)
{
    const char *dir = PortTracksFolder();
    char **files;
    int count, i;

    files = *dir ? SDL_GlobDirectory(dir, "*.trk", SDL_GLOB_CASEINSENSITIVE, &count) : NULL;
    if (files) {
        SDL_qsort(files, count, sizeof(*files), ByName);
        for (i = 0; i < count; i++) {
            char *path;
            if (SDL_asprintf(&path, "%s/%s", dir, files[i]) >= 0) {
                Load(path);
                SDL_free(path);
            }
        }
        SDL_free(files);
    }
}

/* The program's own tracks and the player's. */
static void LoadAll(void)
{
    char what[32];
    int i;

    for (i = 0; i < portTrackDataCount; i++) {
        SDL_snprintf(what, sizeof(what), "%d of the program's", i);
        if (trackCount < NEW_TRACK_LIMIT) Add(portTrackData[i].data, portTrackData[i].size, what, 1);
    }
    Installed();
}

/* (tools/tracks: a track being made, tried without building the program again: the only one then) */
static const char *OneFile(void)
{
    const char *one = SDL_getenv("WIPEOUT_TRACK_FILE");

    return one && one[0] ? one : NULL;
}

int NewTrackCount(void)
{
    if (!loaded) {
        loaded = 1;
        if (OneFile()) {
            Load(OneFile());
        } else if (!SDL_getenv("WIPEOUT_TRACE")) { /* (lockstep comparisons: the console's own menus) */
            LoadAll();
        }
    }
    return trackCount;
}

int NewTracksOffered(void)
{
    return OneFile() || (portSettings.conceptTracks && !SDL_getenv("WIPEOUT_TRACE"));
}

const NewTrack *NewTrackOf(int index)
{
    return index >= 0 && index < trackCount ? &tracks[index] : NULL;
}
