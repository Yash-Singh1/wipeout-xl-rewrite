/* The original Wipeout's tracks, raced in Wipeout XL (the debug console's Files tab picks the player's copy
   of the original: its PlayStation disc image, a .cue, or a folder of its data, the disc's WIPEOUT folder).

   XL loads a track the way the original did, from the same kinds of files: XL's track.wad is the original's
   track.trv, .trf, .trs and .vew (vertices, faces, sections, view lists), library.cmp and .ttf (the track's
   textures and tiles), scene.cmp, sky.cmp, scene.prm and sky.prm, one after the other, in the same formats
   (XL's sections have two more bytes, bump and snow, where the original's records had padding). Besides
   the wad XL reads the faces' textures and flags again from track.tex, and the arcade's checkpoints, with
   their bonus seconds, from cpoint<class>.chk. So an original track is raced as a guest in the slot of
   Talon's Reach (folder 1): while it is chosen, the game's reads of that track's files are answered with
   the files made here from the original's (the game's file layer asks PortOriginalFileInfo and
   PortOriginalRead first), and the game side (game/src/portorig.c) gives the slot the guest's start line
   and sky. Where the original has no view lists (some copies of its data leave track.vew out), each
   section sees the sections around and ahead of it; the far view draws the rest. */
#include <SDL3/SDL.h>
#include <stdio.h>
#include <string.h>

#include "discimage.h"
#include "newtracks.h"
#include "original.h"
#include "platform.h"
#include "saturn.h"
#include "settings.h"
#include "psx/disc.h"
#include "psyq.h" /* (LoadImage: Wipeout 64's animated scenery) */

#define SECTION_BYTES 156 /* a track section record (the original's and XL's alike) */
#define FACE_BYTES 20

/* The seconds each of a guest's gates adds to the clock (the start line's, then those a third and two thirds round
   the lap; see MakeCheckpoints): measured with tools/checkpoint_times.py, which times XL's autopilot from each gate
   to the next and gives half as long again, as XL's own tracks give their gates (half as long again as the
   autopilot's lap, about, at Venom and Rapier). */
typedef struct GateSeconds {
    int seconds[3];
} GateSeconds;

/* The original's circuits, each a Venom and a Rapier track (the folders track01 .. track14), with the
   start line's section, the sky's height and the gates' seconds. */
static const struct {
    int folder;
    const char *name;
    int shipClass; /* XL's: 1 Venom, 2 Rapier */
    int startLine;
    int skyY;
    const char *model; /* its circuit's model in the original's common/track.prm (its track menu's) */
    GateSeconds gates;
} originals[] = {
    {2, "ALTIMA VII", 1, 27, -2520, "altima", {{27, 29, 28}}},
    {3, "ALTIMA VII", 2, 27, -1930, "altima", {{24, 23, 23}}},
    {4, "KARBONIS V", 1, 16, -5000, "karbonis", {{16, 19, 18}}},
    {5, "KARBONIS V", 2, 16, -5000, "karbonis", {{12, 15, 15}}},
    {1, "TERRAMAX", 1, 27, -820, "terramax", {{16, 18, 18}}},
    {6, "TERRAMAX", 2, 27, 0, "terramax", {{14, 15, 15}}},
    {12, "KORODERA", 1, 16, -2120, "korrodera", {{28, 29, 27}}},
    {7, "KORODERA", 2, 16, -2260, "korrodera", {{24, 25, 23}}},
    {8, "ARRIDOS IV", 1, 16, -40, "arridos", {{25, 26, 23}}},
    {11, "ARRIDOS IV", 2, 16, -240, "arridos", {{20, 20, 19}}},
    {9, "SILVERSTREAM", 1, 16, -2700, "silverstream", {{20, 8, 31}}},
    {13, "SILVERSTREAM", 2, 16, -2700, "silverstream", {{18, 7, 24}}},
    {10, "FIRESTAR", 1, 27, 0, "firestar", {{23, 23, 21}}},
    {14, "FIRESTAR", 2, 27, 0, "firestar", {{19, 18, 17}}},
};
#define ORIGINALS ((int)SDL_arraysize(originals))

static char source[1024];       /* the disc image or the folder */
static Disc *disc;              /* when the source is a disc image */
static char folder[1100];       /* when it is a folder: the one holding track01 .. track14 */
static int present[ORIGINALS];  /* the tracks the source has */
static int presentCount;

/* Wipeout 64 (the player's cartridge image): each track a wad of the same files, its scenery in three
   (common, and for one player or several), and after it a copy of its faces' textures and flags. */
#define MAX_WADS 16
static uint8_t *rom;            /* the cartridge, in its own (big-endian) byte order */
static size_t romSize;
static char romSource[1024];
static size_t wads[MAX_WADS];   /* where each track's wad starts */
static int wadCount;
static size_t frontEnd;         /* the wad of its menus' files (frntEnd.cmp, models.prm...), 0 when not found */
static size_t effects;          /* ... of its scenery's moving pictures (steam.cmp, fan.cmp...) */
/* Its tracks in the cartridge's order (its own track list's, each entry with its wad's place), and their models in
   its menus' models.prm */
static const char *const n64Names[] = {"KLIES BRIDGE", "QORON IV", "SOKANA", "DYRONESS", "MACHAON II", "TERAFUMOS",
                                       "VELOCITAR"};
static const char *const n64Models[] = {"klies", "qoron", "sokana", "dyroness", "machaon", "terafumos", "velocitar"};
static const GateSeconds n64Gates[] = {{{12, 12, 13}}, {{18, 19, 18}}, {{18, 21, 20}}, {{12, 15, 15}},
                                       {{18, 18, 20}}, {{16, 15, 17}}, {{17, 19, 19}}}; /* (raced at Rapier) */

/* The guests the class menu offers: the port's own tracks (newtracks.c), the original's the source has, then
   Wipeout 64's. */
enum { FROM_ORIGINAL, FROM_64, FROM_NEW };
typedef struct Guest {
    int from;
    int track;                  /* an index of originals[], or of wads[], or NewTrackOf's */
    const char *name;
    int shipClass;              /* XL's: 1 Venom, 2 Rapier */
    int startLine;              /* in XL's section numbers */
    int skyY;
} Guest;
static Guest guests[NEW_TRACK_LIMIT + ORIGINALS + MAX_WADS];
static int guestCount;
static int chosen = -1;         /* the track raced, an index of guests[], or -1 */

/* The files made for the chosen track, as the game asks for them in Talon's Reach's folder. */
enum { FILE_WAD, FILE_TEX, FILE_CHK0, FILE_CHK1, FILE_CHK2, FILE_CHK3, FILES };
static const char *const fileNames[FILES] = {"track.wad", "track.tex", "cpoint0.chk", "cpoint1.chk", "cpoint2.chk",
                                             "cpoint3.chk"};
static uint8_t *files[FILES];
static size_t fileSizes[FILES];
static size_t raceModels;       /* Wipeout 64's pit/sign models and textures. */
static uint8_t *markerModel, *markerTextures;
static size_t markerModelSize, markerTexturesSize;
/* The original's track models (its common/track.prm), asked for as the menus' MODELS_NAME in XL's common
   folder: read at the first ask, read at the virtual sector after the guest's files. */
#define MODELS_NAME "\\origtrk.prm"
static uint8_t *modelsFile;
static size_t modelsSize;
/* ... and its track menu's pictures of its circuits (its textures/track.cmp), asked for as PICTURES_NAME: read at
   the virtual sector after the models */
#define PICTURES_NAME "\\origpics.cmp"
static uint8_t *picturesFile;
static size_t picturesSize;
static int builtFor = -1;
static int libraryTextures;     /* the TIMs of the built track's library.cmp (its surface's textures) */
static void ListGuests(void);
#define VIRTUAL_LOC 0x40000000  /* the sectors the files are read at: beyond any disc */
#define VIRTUAL_SPAN 0x10000    /* ... 128 MB apart */

/* ---- reading the original's files ---- */

static uint8_t *ReadOriginal(int folderNumber, const char *name, size_t *size); /* (folder 0 common, -1 textures) */

static uint16_t Be16(const uint8_t *p)
{
    return (uint16_t)(p[0] << 8 | p[1]);
}

static void PutBe16(uint8_t *p, int v)
{
    p[0] = (uint8_t)(v >> 8);
    p[1] = (uint8_t)v;
}

/* Keep the two guest games' miniatures within the same rotating viewport. */
static void ScaleMenuModel(uint8_t *object, int vertices)
{
    int i, k, widest = 1;
    int32_t extent;
    for (i = 0; i < vertices; i++) {
        for (k = 0; k < 3; k += 2) {
            int v = (int16_t)Be16(object + 144 + i * 8 + k * 2);
            widest = SDL_max(widest, SDL_abs(v));
        }
    }
    for (i = 0; i < vertices * 3; i++) {
        uint8_t *p = object + 144 + (i / 3) * 8 + (i % 3) * 2;
        PutBe16(p, (int16_t)Be16(p) * 488 / widest);
    }
    extent = (int32_t)((uint32_t)object[52] << 24 | object[53] << 16 | object[54] << 8 | object[55]);
    extent = (int32_t)((int64_t)extent * 488 / widest);
    object[52] = (uint8_t)(extent >> 24), object[53] = (uint8_t)(extent >> 16);
    object[54] = (uint8_t)(extent >> 8), object[55] = (uint8_t)extent;
}

/* On the 1995 disc the road is a shallow channel with four vertices per
   cross section. Broaden it at menu scale, preserving the original faces
   at forks and jumps. A handful of tapered solids give each course its
   own skyline. Heights are negative upwards in a PRM. */
enum { MENU_SOLIDS = 16, SOLID_BYTES = 8 * 8 + 5 * 16 };

static int OriginalSkyline(uint8_t *object, int vertices, int faces)
{
    static const struct {
        int body, top, baseWidth, topWidth, height;
    } terrain[] = {
        {0x43876a, 0xe2e4cb, 74, 15, 122}, /* Altima */
        {0x546b99, 0xfcca42, 29, 24, 144}, /* Karbonis */
        {0xb76636, 0xfbc478, 63, 41, 86},  /* Terramax */
        {0x985343, 0xff572e, 23, 15, 153}, /* Korodera */
        {0xb88245, 0xffdf94, 48, 8, 116},  /* Arridos */
        {0x75aace, 0xe8fbff, 46, 4, 141},  /* Silverstream */
        {0x874141, 0xff721b, 81, 26, 112}, /* Firestar */
    };
    int course, i, j, k;
    uint8_t *v = object + 144, *polys = v + vertices * 8;
    static const int corners[][4] = {{0,1,4,5},{1,2,5,6},{2,3,6,7},{3,0,7,4},{4,5,7,6}};
    static const int shade[] = {190, 255, 164, 115, 255};

    for (course = 0; course < (int)SDL_arraysize(terrain); course++)
        if (!strncmp((char *)object, originals[course * 2].model, 16)) break;
    if (course == SDL_arraysize(terrain) || vertices < 64 || vertices + 8 * MENU_SOLIDS > 1000 ||
        Be16(object + 24) || faces > 65535 - 5 * MENU_SOLIDS) return 0;

    for (i = 0; i + 3 < vertices; i += 4) {
        uint8_t *row = v + i * 8;
        int mid[3] = {0}, ok = 1;
        for (k = 0; k < 3; k++) {
            for (j = 0; j < 4; j++) mid[k] += (int16_t)Be16(row + 8*j + 2*k);
            mid[k] /= 4;
            for (j = 0; j < 4; j++)
                if (SDL_abs((int16_t)Be16(row + 8*j + 2*k) - mid[k]) > 23) ok = 0;
        }
        if (!ok) continue; /* irregular junction */
        for (j = 0; j < 4; j++) {
            for (k = 0; k < 3; k++) {
                uint8_t *p = row + 8*j + 2*k;
                PutBe16(p, mid[k] + ((int16_t)Be16(p) - mid[k]) * (k == 1 ? 3 : 2));
            }
        }
    }
    for (i = 0; i < MENU_SOLIDS; i++) {
        /* Anchor alternate bridge piers and landmarks to the course.
           The section's outside edge gives us the local lateral axis. */
        int base = (vertices / 4) * i / MENU_SOLIDS * 4;
        uint8_t *row = v + base*8;
        int x = (int16_t)Be16(row), y = (int16_t)Be16(row+2), z = (int16_t)Be16(row+4);
        int dx = (int16_t)Be16(row+24)-x, dz = (int16_t)Be16(row+28)-z;
        int pier = !(i & 1);
        int side = (x*dx + z*dz < 0 ? 1 : -1);
        int height = pier ? 0 : terrain[course].height * (5 + i%4) / 8;
        x += dx / 2;
        z += dz / 2;
        if (!pier) {
            double offset = side * (terrain[course].baseWidth + 23) / SDL_max(1., SDL_sqrt(dx*dx + dz*dz));
            x += (int)(dx*offset);
            z += (int)(dz*offset);
        }
        for (j = 0; j < 8; j++) {
            uint8_t *p = polys + (8*i+j)*8;
            int r = pier ? 12 : j < 4 ? terrain[course].baseWidth : terrain[course].topWidth;
            PutBe16(p, x + ((j+1)&2 ? r : -r));
            PutBe16(p+2, y + (j < 4 ? 81 : -height));
            PutBe16(p+4, z + (j&2 ? r : -r));
            PutBe16(p+6, 0);
        }
        for (j = 0; j < 5; j++) {
            uint8_t *p = polys + MENU_SOLIDS*64 + (i*5+j)*16;
            int colour = pier ? 0xb74a2d : j == 4 ? terrain[course].top : terrain[course].body;
            memset(p, 0, 16);
            PutBe16(p, 3);
            for (k = 0; k < 4; k++) PutBe16(p+4+k*2, vertices + 8*i + corners[j][k]);
            for (k = 0; k < 3; k++) p[12+k] = ((colour >> (16-8*k)) & 255) * shade[j] / 255;
        }
    }
    PutBe16(object+16, vertices + 8*MENU_SOLIDS);
    PutBe16(object+32, faces + 5*MENU_SOLIDS);
    PutBe16(object+52, 0);
    PutBe16(object+54, 1024);
    return MENU_SOLIDS * SOLID_BYTES;
}

/* The original's track menu models (common/track.prm) in XL's model format. That file has flat and gouraud quads
   only (F4, G4), in a record of their own: the type, the four corners, two bytes left over from the tool that
   wrote it, and each colour as eight bytes (four of nothing, then red, green, blue); after each the two
   PlayStation packets its menu drew it with (double-buffered, left over too). They become XL's F4 and G4 (type,
   flag, corners, colours). NULL when the file is not one of those. */
static uint8_t *OriginalModels(size_t *size)
{
    /* by type (3 F4, 7 G4): the menu file's record (with its packets) and XL's, the colours */
    static const int record[9] = {0, 0, 0, 16 + 2 * 24, 0, 0, 0, 28 + 2 * 36, 0};
    static const int xlRecord[9] = {0, 0, 0, 16, 0, 0, 0, 28, 0};
    static const int colours[9] = {0, 0, 0, 1, 0, 0, 0, 4, 0};
    size_t length, in = 0, out = 0;
    int count = 0;
    uint8_t *file = ReadOriginal(0, "track.prm", &length), *models;

    if (!file || !(models = SDL_malloc(length + ORIGINALS/2 * MENU_SOLIDS * SOLID_BYTES))) {
        SDL_free(file);
        return NULL;
    }
    while (in + 144 <= length) {
        /* the object and its skeleton (144 bytes), its vertices and normals, its primitives (big-endian) */
        int vertices = (int16_t)(file[in + 16] << 8 | file[in + 17]);
        int normals = (int16_t)(file[in + 24] << 8 | file[in + 25]);
        int primitives = (int16_t)(file[in + 32] << 8 | file[in + 33]), i;
        size_t fixed = 144 + (size_t)SDL_max(vertices, 0) * 8 + (size_t)SDL_max(normals, 0) * 8;

        if (++count > ORIGINALS/2 || vertices < 0 || normals < 0 || primitives < 0 || in + fixed > length) {
            break;
        }
        memcpy(models + out, file + in, fixed);
        ScaleMenuModel(models + out, vertices);
        out += OriginalSkyline(models + out, vertices, primitives);
        in += fixed;
        out += fixed;
        for (i = 0; i < primitives; i++) {
            int type = in + 2 <= length ? (file[in] << 8 | file[in + 1]) : 0, k;
            uint8_t *to = models + out;

            if (type < 1 || type > 8 || !record[type] || in + (size_t)record[type] > length) {
                SDL_free(file);
                SDL_free(models);
                return NULL;
            }
            memset(to, 0, (size_t)xlRecord[type]);
            memcpy(to, file + in, 2);              /* the type (the flag 0: drawn from either side) */
            memcpy(to + 4, file + in + 2, 8);      /* the corners */
            for (k = 0; k < colours[type]; k++) {
                const uint8_t *rgb = file + in + 16 + 8*k;
                uint8_t *lit = to + 12 + 4*k;
                lit[0] = SDL_min(255, 3 * rgb[0] + 30);
                lit[1] = SDL_min(255, 2 * rgb[1] + 42);
                lit[2] = SDL_min(255, rgb[2] + 36);
            }
            in += (size_t)record[type];
            out += (size_t)xlRecord[type];
        }
    }
    SDL_free(file);
    if (in != length) {
        SDL_free(models);
        return NULL;
    }
    *size = out;
    return models;
}

static const uint8_t *WadPart(size_t at, const char *name, size_t *size);

/* Wipeout 64's track models, from its menus' models.prm (XL's format already, flat and gouraud shaded), each made
   as large as XL's own track models look in the menu (its are of all sizes): its widest 488 units, XL's 650 at the
   depth they are drawn, 1800, against the guests' 1350. */
static uint8_t *Wipeout64Models(size_t *size)
{
    size_t length, in = 0, out = 0;
    const uint8_t *file = frontEnd ? WadPart(frontEnd, "models.prm", &length) : NULL;
    uint8_t *models;

    if (!file || !(models = SDL_malloc(length))) {
        return NULL;
    }
    while (in + 144 <= length) {
        int vertices = (int16_t)(file[in + 16] << 8 | file[in + 17]);
        int normals = (int16_t)(file[in + 24] << 8 | file[in + 25]);
        int primitives = (int16_t)(file[in + 32] << 8 | file[in + 33]), i, k, wanted = 0;
        size_t at = in + 144 + (size_t)SDL_max(vertices, 0) * 8 + (size_t)SDL_max(normals, 0) * 8;

        if (vertices < 0 || normals < 0 || primitives < 0 || at > length) {
            break;
        }
        for (i = 0; i < primitives && at + 2 <= length; i++) {
            /* (the record sizes of XL's primitives: F3 FT3 F4 FT4 G3 GT3 G4 GT4, sprites, lit ones, splines, lights) */
            static const int sizes[24] = {0, 16, 28, 16, 32, 24, 36, 28, 44, 0, 16, 16,
                                          16, 28, 20, 32, 28, 40, 36, 52, 56, 16, 28, 40};
            int type = file[at] << 8 | file[at + 1];

            if (type < 1 || type > 23 || !sizes[type]) {
                SDL_free(models);
                return NULL;
            }
            at += (size_t)sizes[type];
        }
        for (k = 0; k < (int)SDL_arraysize(n64Models); k++) {
            wanted |= !strncmp((const char *)file + in, n64Models[k], 16);
        }
        if (wanted && at <= length) {
            uint8_t *object = models + out;

            memcpy(object, file + in, at - in);
            ScaleMenuModel(object, vertices);
            out += at - in;
        }
        in = at;
    }
    *size = out;
    return out ? models : (SDL_free(models), NULL);
}

/* The menus' guest track models (MODELS_NAME): the port's own tracks', the original's, then Wipeout 64's. */
static uint8_t *MenuModels(size_t *size)
{
    size_t sizes[2] = {0, 0}, total = 0, at = 0;
    uint8_t *others[2], *all;
    int i;

    others[0] = presentCount ? OriginalModels(&sizes[0]) : NULL;
    others[1] = Wipeout64Models(&sizes[1]);
    for (i = 0; i < NewTrackCount(); i++) {
        total += NewTrackOf(i)->sizes[TRACK_MENU_MODEL];
    }
    all = SDL_malloc(total + sizes[0] + sizes[1] + 1);
    for (i = 0; i < NewTrackCount(); i++) {
        memcpy(all + at, NewTrackOf(i)->parts[TRACK_MENU_MODEL], NewTrackOf(i)->sizes[TRACK_MENU_MODEL]);
        at += NewTrackOf(i)->sizes[TRACK_MENU_MODEL];
    }
    for (i = 0; i < 2; i++) {
        if (others[i]) {
            memcpy(all + at, others[i], sizes[i]);
            at += sizes[i];
        }
        SDL_free(others[i]);
    }
    *size = at;
    return at ? all : (SDL_free(all), NULL);
}

static uint8_t *ReadOriginal(int folderNumber, const char *name, size_t *size)
{
    char path[1300];
    void *data;

    if (disc) {
        int32_t lba;
        uint32_t length;

        if (folderNumber > 0) {
            SDL_snprintf(path, sizeof(path), "\\WIPEOUT\\TRACK%02d\\%s", folderNumber, name);
        } else {
            /* (folder 0: the common files; -1: the textures) */
            SDL_snprintf(path, sizeof(path), "\\WIPEOUT\\%s\\%s", folderNumber ? "TEXTURES" : "COMMON", name);
        }
        for (char *c = path; *c; c++) {
            *c = (char)SDL_toupper((unsigned char)*c);
        }
        if (!DiscFindFile(disc, path, &lba, &length)) {
            return NULL;
        }
        data = SDL_malloc(((size_t)length + 2047) / 2048 * 2048 + 1);
        if (!data || !DiscReadData(disc, lba, (int)((length + 2047) / 2048), data)) {
            SDL_free(data);
            return NULL;
        }
        *size = length;
        return data;
    }
    /* a folder: the names as the disc has them or in lower case */
    if (folderNumber > 0) {
        SDL_snprintf(path, sizeof(path), "%s/track%02d/%s", folder, folderNumber, name);
    } else {
        SDL_snprintf(path, sizeof(path), "%s/%s/%s", folder, folderNumber ? "textures" : "common", name);
    }
    if ((data = SDL_LoadFile(path, size))) {
        return data;
    }
    if (folderNumber > 0) {
        SDL_snprintf(path, sizeof(path), "%s/TRACK%02d/%s", folder, folderNumber, name);
    } else {
        SDL_snprintf(path, sizeof(path), "%s/%s/%s", folder, folderNumber ? "TEXTURES" : "COMMON", name);
    }
    for (char *c = path + strlen(folder); *c; c++) {
        *c = (char)SDL_toupper((unsigned char)*c);
    }
    return SDL_LoadFile(path, size);
}

static int HasTrack(int folderNumber)
{
    size_t size;
    uint8_t *data = ReadOriginal(folderNumber, "track.trs", &size);

    SDL_free(data);
    return data != NULL;
}

void PortOriginalClose(void)
{
    if (disc) {
        DiscClose(disc);
        disc = NULL;
    }
    source[0] = folder[0] = 0;
    presentCount = 0;
    memset(present, 0, sizeof(present));
    SDL_free(modelsFile);
    modelsFile = NULL;
    modelsSize = 0;
    SDL_free(picturesFile);
    picturesFile = NULL;
    picturesSize = 0;
    ListGuests();
}

int PortOriginalOpen(const char *path, char *message, int messageSize)
{
    SDL_PathInfo info;
    char error[256];
    int i;

    PortOriginalClose();
    if (!path || !path[0]) {
        SDL_snprintf(message, (size_t)messageSize, "No copy of the original Wipeout chosen.");
        return 0;
    }
    if (!SDL_GetPathInfo(path, &info)) {
        SDL_snprintf(message, (size_t)messageSize, "%s is not there.", path);
        return 0;
    }
    if (info.type == SDL_PATHTYPE_DIRECTORY) {
        /* the WIPEOUT folder itself, or the folder holding it */
        static const char *const inside[] = {"", "/wipeout", "/WIPEOUT"};

        for (i = 0; i < (int)SDL_arraysize(inside); i++) {
            SDL_snprintf(folder, sizeof(folder), "%s%s", path, inside[i]);
            if (HasTrack(1) || HasTrack(2)) {
                break;
            }
        }
        if (i == (int)SDL_arraysize(inside)) {
            folder[0] = 0;
        }
    } else {
        char cue[1200];

        /* (an archive or a .bin: its .cue, discimage.c) */
        if (!PortDiscImage(path, cue, sizeof(cue), message, (size_t)messageSize)) {
            return 0;
        }
        disc = DiscOpen(cue, error, sizeof(error));
        if (!disc) {
            SDL_snprintf(message, (size_t)messageSize, "%s", error);
            return 0;
        }
    }
    for (i = 0; i < ORIGINALS; i++) {
        present[i] = (disc || folder[0]) && HasTrack(originals[i].folder);
        presentCount += present[i];
    }
    if (!presentCount) {
        SDL_snprintf(message, (size_t)messageSize,
                     "No tracks of the original Wipeout there (a folder WIPEOUT with TRACK01 .. TRACK14 is wanted).");
        PortOriginalClose();
        return 0;
    }
    SDL_strlcpy(source, path, sizeof(source));
    ListGuests();
    SDL_snprintf(message, (size_t)messageSize, "%d of the original's %d tracks found.", presentCount, ORIGINALS);
    return presentCount;
}

const char *PortOriginalSource(void)
{
    return source;
}

/* ---- the tracks, for the game ---- */

static void Wipeout64Guests(void);

/* The guests: the port's own, the original's tracks the source has, in the original's order, then Wipeout 64's. */
static void ListGuests(void)
{
    int i;

    guestCount = 0;
    chosen = -1;
    builtFor = -1;
    SDL_free(modelsFile); /* (made again from the sources now in use, at the next ask) */
    modelsFile = NULL;
    SDL_free(picturesFile);
    picturesFile = NULL;
    for (i = 0; i < NewTrackCount(); i++) {
        const NewTrack *t = NewTrackOf(i);

        guests[guestCount++] = (Guest){FROM_NEW, i, t->name, t->shipClass, t->startLine, t->skyY};
    }
    for (i = 0; i < ORIGINALS; i++) {
        if (present[i]) {
            Guest *g = &guests[guestCount++];

            g->from = FROM_ORIGINAL;
            g->track = i;
            g->name = originals[i].name;
            g->shipClass = originals[i].shipClass;
            g->startLine = originals[i].startLine;
            g->skyY = originals[i].skyY;
        }
    }
    Wipeout64Guests();
}

/* The settings' copies (or the tests': WIPEOUT_ORIGINAL, WIPEOUT_64; their hidden runs read no settings),
   opened the first time the game asks. */
static void OpenSettings(void)
{
    static int tried;
    char message[256];
    const char *path;

    if (tried) {
        return;
    }
    tried = 1;
    ListGuests(); /* (the port's own, with neither copy) */
    path = SDL_getenv("WIPEOUT_ORIGINAL");
    if (!path && !portConfig.hidden) {
        path = portSettings.originalPath;
    }
    if (!source[0] && path && path[0]) {
        PortOriginalOpen(path, message, sizeof(message));
    }
    path = SDL_getenv("WIPEOUT_64");
    if (!path && !portConfig.hidden) {
        path = portSettings.wipeout64Path;
    }
    if (!romSource[0] && path && path[0]) {
        PortWipeout64Open(path, message, sizeof(message));
    }
}

int PortOriginalTrackCount(void)
{
    OpenSettings();
    return guestCount;
}

/* The port's own tracks: the first of the guests. */
int PortNewTrackCount(void)
{
    OpenSettings();
    return NewTrackCount();
}

int PortOriginalTrackIsNew(void)
{
    return chosen >= 0 && guests[chosen].from == FROM_NEW;
}

/* Of the track chosen, one of the port's own: the two sections its pit lane leaves the road from (which: 0, 1), its
   weather, and how its scenery moves (portnew.c). */
int PortNewTrackPit(int which)
{
    return PortOriginalTrackIsNew() ? NewTrackOf(guests[chosen].track)->pit[which] : 0;
}

uint32_t PortNewTrackOpeningView(void)
{
    return PortOriginalTrackIsNew() ? NewTrackOf(guests[chosen].track)->openingView : 0;
}

int PortNewTrackWeather(void)
{
    return PortOriginalTrackIsNew() ? NewTrackOf(guests[chosen].track)->weather : 0;
}

const char *PortNewTrackText(void)
{
    return PortOriginalTrackIsNew() ? NewTrackOf(guests[chosen].track)->text : "";
}

const unsigned char *PortNewTrackMotion(void)
{
    return PortOriginalTrackIsNew() ? NewTrackOf(guests[chosen].track)->parts[TRACK_MOTION] : NULL;
}

int PortOriginalFoundCount(void)
{
    OpenSettings();
    return presentCount;
}

const char *PortOriginalTrackName(int index)
{
    return index >= 0 && index < guestCount ? guests[index].name : "";
}

int PortOriginalHasModels(void)
{
    OpenSettings();
    if (!modelsFile && guestCount) {
        modelsFile = MenuModels(&modelsSize);
    }
    return modelsFile != NULL;
}

static uint8_t *MakePictures(size_t *size);

int PortOriginalHasPictures(void)
{
    OpenSettings();
    if (!picturesFile && presentCount) {
        picturesFile = MakePictures(&picturesSize);
    }
    return picturesFile != NULL;
}

int PortOriginalTrackPicture(int index)
{
    /* (originals[] is in its circuits' order, each a Venom and a Rapier track, as the pictures are) */
    return index >= 0 && index < guestCount && guests[index].from == FROM_ORIGINAL ? guests[index].track / 2 : -1;
}

const char *PortOriginalTrackModel(int index)
{
    if (index < 0 || index >= guestCount) {
        return NULL;
    }
    if (guests[index].from == FROM_NEW) {
        return NewTrackOf(guests[index].track)->model;
    }
    if (guests[index].from == FROM_64) {
        return guests[index].track < (int)SDL_arraysize(n64Models) ? n64Models[guests[index].track] : NULL;
    }
    return originals[guests[index].track].model;
}

const char *PortOriginalTrackGame(int index)
{
    return index >= 0 && index < guestCount && guests[index].from == FROM_64 ? "WIPEOUT 64" : "THE ORIGINAL WIPEOUT";
}

int PortOriginalTrackClass(int index)
{
    return index >= 0 && index < guestCount ? guests[index].shipClass : 1;
}

void PortOriginalTrackSelect(int index)
{
    chosen = index >= 0 && index < guestCount ? index : -1;
}

int PortOriginalTrack(void)
{
    return chosen;
}

int PortOriginalTrackIs64(void)
{
    return chosen >= 0 && guests[chosen].from == FROM_64;
}

int PortOriginalStartLine(void)
{
    return chosen < 0 ? 0 : guests[chosen].startLine;
}

int PortOriginalLibraryTextures(void)
{
    return chosen >= 0 && builtFor == chosen ? libraryTextures : 0;
}

int PortOriginalSkyY(void)
{
    return chosen < 0 ? 0 : guests[chosen].skyY;
}

/* ---- XL's files from the original's ---- */

/* View lists where the original's track.vew is missing: for each detail level (near, middle, far) the runs
   (first section, count) of sections in file order around and ahead of each section, the same for every
   direction the camera may face, as many as XL's own lists hold (four sections near, the most its
   subdivision of near faces has room for, four in the middle); the section records get the lists'
   lengths. */
static uint8_t *MakeViewLists(uint8_t *sections, int count, size_t *size)
{
    static const int from[3] = {-1, 3, -8}, to[3] = {3, 7, 45};
    uint8_t *out = SDL_malloc((size_t)count * 3 * 5 * 6 * 2);
    size_t at = 0;
    int i, level, direction;

    for (i = 0; i < count; i++) {
        for (level = 0; level < 3; level++) {
            int runs[6], runCount = 0, first = ((i + from[level]) % count + count) % count;
            int length = SDL_min(to[level] - from[level], count);

            if (level == 2) {
                /* far: behind (up to the near ones) and ahead (from the middle ones on) */
                int behind = ((i - 8) % count + count) % count, ahead = (i + 7) % count;

                runs[runCount++] = behind;
                runs[runCount++] = SDL_min(7, count - behind);
                first = ahead;
                length = SDL_min(38, count);
            }
            while (length > 0 && runCount < 6) {
                int run = SDL_min(length, count - first);

                runs[runCount++] = first;
                runs[runCount++] = run;
                length -= run;
                first = 0;
            }
            for (direction = 0; direction < 5; direction++) {
                int k;

                for (k = 0; k < runCount; k++) {
                    PutBe16(out + at, runs[k]);
                    at += 2;
                }
                /* north, south, east, west and all: counts at 96, 102, 108, 114 and 120, one per level */
                PutBe16(sections + (size_t)i * SECTION_BYTES + 96 + direction * 6 + level * 2, runCount);
            }
        }
    }
    *size = at;
    return out;
}

/* The arcade's checkpoints (gates): the start line, then a third and two thirds round the lap (NumberSections). A
   gate is a section whose track faces say CHECKPOINT (track.tex); its cell gives the seconds it adds to the clock
   (which starts with the class's own time), the track's measured ones (GateSeconds). The same for every class: a
   guest is raced at its own. */
static int gates[3];        /* the gates' section numbers */
static int gateCount = 3;
static int mainSections;    /* the sections of the main loop (a lap) */

static uint8_t *MakeCheckpoints(size_t *size)
{
    const Guest *guest = &guests[chosen];
    static const GateSeconds unknown = {{18, 18, 18}}; /* (a cartridge with more tracks than Wipeout 64's own) */
    const int *seconds = guest->from != FROM_64 ? originals[guest->track].gates.seconds
                         : guest->track < (int)SDL_arraysize(n64Gates) ? n64Gates[guest->track].seconds
                         : unknown.seconds;
    uint8_t *out = SDL_calloc(1, 36);
    int i;

    for (i = 0; i < 6; i++) {
        uint8_t *cell = out + i * 6;
        /* (an unused cell has no seconds: the checkpoint droids take a cell with seconds for a gate) */
        int section = i < gateCount ? gates[i] : -1, bonus = i < gateCount ? seconds[i] : 0;

        /* Keep the guest's existing lap budget when its original course has two gates. */
        if (guest->from == FROM_64 && gateCount == 2 && i < 2) {
            int total = seconds[0] + seconds[1] + seconds[2];
            bonus = (total + (i == 0)) / 2;
        }

        cell[0] = (uint8_t)section;
        cell[1] = (uint8_t)(section >> 8);
        cell[2] = (uint8_t)bonus;
        cell[3] = (uint8_t)(bonus >> 8);
    }
    *size = 36;
    return out;
}

static void FreeAnimations(void);

static void FreeFiles(void)
{
    int i;

    for (i = 0; i < FILES; i++) {
        SDL_free(files[i]);
        files[i] = NULL;
        fileSizes[i] = 0;
    }
    builtFor = -1;
    libraryTextures = 0;
    FreeAnimations();
    SDL_free(markerModel); markerModel = NULL;
    SDL_free(markerTextures); markerTextures = NULL;
    markerModelSize = markerTexturesSize = 0;
}

static int32_t Be32(const uint8_t *p)
{
    return (int32_t)((uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3]);
}

/* The sections' numbers, as XL gives them when it loads a track (InitWeaponGrids; the original's files
   have none of their own: the original numbered its sections when it loaded them, differently): along the
   main loop from the first section, and where a branch starts (its first section says JunctionStart) the
   branch's sections, then on along the main loop after them. Then the gates: the start line and a third and
   two thirds of the main loop on, each moved to the nearest section every way round the lap goes through, two
   sections or more from where ways part or meet. A gate on one of two ways (XL's tracks have none) gave nothing to
   a ship that took the other, and one where they meet nothing to a ship that went from the way it came along to
   the section after it in one step. */
#define FIELD32(s, at) Be32(sections + (size_t)(s) * SECTION_BYTES + (at))
#define FLAGS(s) Be16(sections + (size_t)(s) * SECTION_BYTES + 150)

/* numbers[] for each section; returns the length of the main loop (in sections). */
static int Number(const uint8_t *sections, int count, int *numbers)
{
    int section = 0, number = 0, guard, i, main = 0;

    for (i = 0; i < count; i++) {
        numbers[i] = 0;
    }
    for (guard = 0; guard < count * 2; guard++) {
        int junction = FIELD32(section, 0);

        numbers[section] = number;
        main++;
        if (junction >= 0 && junction < count && (FLAGS(junction) & 16)) {
            int original = section, branch = junction, k;

            for (k = 0; k < count; k++) {
                numbers[branch] = ++number;
                branch = FIELD32(branch, 8);
                if (branch < 0 || branch >= count || FIELD32(branch, 0) != -1) {
                    break;
                }
            }
            section = FIELD32(original, 8);
            if (section < 0 || section >= count) {
                break;
            }
            numbers[section] = ++number;
            main++;
            if (section == 0) {
                break;
            }
        }
        section = FIELD32(section, 8);
        number++;
        if (section <= 0 || section >= count) {
            break;
        }
    }
    return main;
}

/* Whether every way round the lap from `from` back to it goes through `section`: the ways are the sections' next
   ones and their junctions (where a way parts or meets another). */
static int OnEveryWay(const uint8_t *sections, int count, int from, int section)
{
    int *queue = SDL_malloc(sizeof(int) * (size_t)count * 2);
    uint8_t *seen = SDL_calloc((size_t)count, 1);
    int head = 0, tail = 0, back = 0;

    queue[tail++] = from;
    seen[from] = 1;
    while (head < tail && !back) {
        int at = queue[head++], next[2], k;

        next[0] = FIELD32(at, 8);
        next[1] = FIELD32(at, 0);
        for (k = 0; k < 2; k++) {
            if (next[k] == from) {
                back = 1;
            } else if (next[k] >= 0 && next[k] < count && next[k] != section && !seen[next[k]]) {
                seen[next[k]] = 1;
                queue[tail++] = next[k];
            }
        }
    }
    SDL_free(queue);
    SDL_free(seen);
    return !back;
}

/* Whether `section` and the two before and after it are on one way: no junction, nor a way's start or end. */
static int Plain(const uint8_t *sections, int count, int section)
{
    int before = section, after = section, k;

    for (k = 0; k < 3; k++) {
        if (before < 0 || before >= count || after < 0 || after >= count || FIELD32(before, 0) != -1 ||
            FIELD32(after, 0) != -1 || (FLAGS(before) & 0x18) || (FLAGS(after) & 0x18)) {
            return 0;
        }
        before = FIELD32(before, 4);
        after = FIELD32(after, 8);
    }
    return 1;
}

static int NumberSections(uint8_t *sections, int count)
{
    int *numbers = SDL_malloc(sizeof(int) * (size_t)(count ? count : 1));
    int section, start = -1, steps, i, guard;

    gateCount = 3;
    mainSections = Number(sections, count, numbers);
    for (i = 0; i < count; i++) {
        PutBe16(sections + (size_t)i * SECTION_BYTES + 152, numbers[i]);
    }
    /* the start line on the main loop, and the gates along it */
    for (section = 0, guard = 0; guard < mainSections; guard++, section = FIELD32(section, 8)) {
        if (numbers[section] == guests[chosen].startLine) {
            start = section;
            break;
        }
    }
    if (start >= 0 && mainSections >= 3) {
        int at[3];

        for (i = 0; i < 3; i++) {
            section = start;
            for (steps = 0; steps < mainSections * i / 3; steps++) {
                section = FIELD32(section, 8);
            }
            at[i] = section;
        }
        for (i = 2; i >= 0; i--) {
            /* (the start line's, judged from the next gate on, which every way goes through) */
            int from = i ? start : at[1];

            int ahead = at[i], behind = at[i];

            for (guard = 0; guard < mainSections / 3; guard++) {
                if (Plain(sections, count, ahead) && OnEveryWay(sections, count, from, ahead)) {
                    at[i] = ahead;
                    break;
                }
                if (i && Plain(sections, count, behind) && OnEveryWay(sections, count, from, behind)) {
                    at[i] = behind; /* (the start line's only ahead: it is where the race starts) */
                    break;
                }
                ahead = FIELD32(ahead, 8);
                behind = FIELD32(behind, 4);
                if (ahead < 0 || ahead >= count || behind < 0 || behind >= count) {
                    break;
                }
            }
            gates[i] = numbers[at[i]];
        }
    }
    SDL_free(numbers);
    return start >= 0 && mainSections >= 3;
}

/* The N64 track already marks its gates. Preserve their positions rather than putting new ones a third
   of a lap apart, which put Qoron's extra sign inside scenery the original checkpoint never occupied. */
static int Wipeout64Gates(const uint8_t *sections, int count, const uint8_t *faces, size_t faceSize)
{
    int section, start = -1, i;
    for (i = 0; i < count; i++) {
        if ((short)Be16(sections + (size_t)i * SECTION_BYTES + 152) == guests[chosen].startLine) start = i;
    }
    if (start < 0) return 0;
    gateCount = 0;
    section = start;
    for (i = 0; i < mainSections; i++) {
        int first = (short)Be16(sections + (size_t)section * SECTION_BYTES + 142);
        int n = (short)Be16(sections + (size_t)section * SECTION_BYTES + 144), j, gate = 0;
        for (j = first; j >= 0 && j < first + n && (size_t)(j + 1) * FACE_BYTES <= faceSize; j++) {
            gate |= (faces[(size_t)j * FACE_BYTES + 15] & 0x81) == 0x81;
        }
        if (gate) {
            if (gateCount == 3) return 0;
            gates[gateCount++] = (short)Be16(sections + (size_t)section * SECTION_BYTES + 152);
        }
        section = FIELD32(section, 8);
        if (section < 0 || section >= count) return 0;
    }
    return gateCount >= 2;
}

static uint8_t *Relocate(const uint8_t *cmp, size_t length, int *paletteSlot, size_t *size);
static int Wipeout64Parts(int index, uint8_t **parts, size_t *sizes);
int PortPrmShiftTextures(char *file, int length, int shift); /* (game/src/port_widen.c) */

static uint8_t *PackPictures(const uint8_t *in, size_t *size);

/* The parts of one of the port's own tracks, already XL's: its texture sequences only to be packed. */
static int NewParts(const NewTrack *t, uint8_t **parts, size_t *sizes)
{
    static const int from[] = {TRACK_TRV, TRACK_TRF, TRACK_TRS, TRACK_VEW, TRACK_LIBRARY, TRACK_TTF,
                               TRACK_SCENE_TEXTURES, TRACK_SKY_TEXTURES, TRACK_SCENE, TRACK_SKY};
    int i;

    for (i = 0; i < (int)SDL_arraysize(from); i++) {
        if (i == 4 || i == 6 || i == 7) {
            parts[i] = PackPictures(t->parts[from[i]], &sizes[i]);
        } else {
            sizes[i] = t->sizes[from[i]];
            parts[i] = SDL_malloc(sizes[i] + 1);
            memcpy(parts[i], t->parts[from[i]], sizes[i]);
        }
    }
    return 1;
}

static int Build(void)
{
    static const char *const wadParts[] = {"track.trv", "track.trf", "track.trs", "track.vew", "library.cmp",
                                           "library.ttf", "scene.cmp", "sky.cmp", "scene.prm", "sky.prm"};
    enum { PARTS = (int)SDL_arraysize(wadParts) };
    uint8_t *parts[PARTS] = {0};
    size_t sizes[PARTS] = {0}, total;
    const Guest *guest = &guests[chosen];
    int from64 = guest->from == FROM_64;
    const NewTrack *own = guest->from == FROM_NEW ? NewTrackOf(guest->track) : NULL;
    int folderNumber = from64 || own ? 0 : originals[guest->track].folder, i, sectionCount, ok = 1;
    uint8_t *wad, *at;

    if (builtFor == chosen) {
        return 1;
    }
    FreeFiles();
    if (own) {
        ok = NewParts(own, parts, sizes);
    } else if (from64) {
        ok = Wipeout64Parts(guest->track, parts, sizes);
    } else {
        for (i = 0; i < PARTS; i++) {
            parts[i] = ReadOriginal(folderNumber, wadParts[i], &sizes[i]);
            if (!parts[i] && i != 3) {
                fprintf(stderr, "original Wipeout: track%02d has no %s\n", folderNumber, wadParts[i]);
                ok = 0;
            }
        }
    }
    sectionCount = ok ? (int)(sizes[2] / SECTION_BYTES) : 0;
    if (ok && !own && !NumberSections(parts[2], sectionCount)) {
        fprintf(stderr, "guest track %s: its sections make no loop\n", guest->name);
        ok = 0;
    }
    if (ok && from64) ok = Wipeout64Gates(parts[2], sectionCount, parts[1], sizes[1]);
    if (ok && !parts[3]) {
        parts[3] = MakeViewLists(parts[2], sectionCount, &sizes[3]);
    }
    if (ok && !from64 && !own) {
        int paletteSlot = 0;

        for (i = 6; i <= 7; i++) {
            size_t size;
            uint8_t *moved = Relocate(parts[i], sizes[i], &paletteSlot, &size);

            if (moved) {
                SDL_free(parts[i]);
                parts[i] = moved;
                sizes[i] = size;
            } else {
                fprintf(stderr, "original Wipeout: track%02d's %s is not a texture sequence\n", folderNumber, wadParts[i]);
            }
        }
    }
    if (ok) {
        /* XL's two bytes after the original's section record (bump, snow): none (Wipeout 64's records are
           XL's) */
        for (i = 0; i < sectionCount && !from64 && !own; i++) {
            parts[2][(size_t)i * SECTION_BYTES + 154] = 0;
            parts[2][(size_t)i * SECTION_BYTES + 155] = 0;
        }
        /* the wad: a count, the entries (name, size twice, a flag), the files */
        total = 2 + PARTS * 25;
        for (i = 0; i < PARTS; i++) {
            total += sizes[i];
        }
        wad = at = SDL_calloc(1, total);
        at[0] = PARTS;
        at += 2;
        for (i = 0; i < PARTS; i++) {
            SDL_strlcpy((char *)at, wadParts[i], 16);
            memcpy(at + 16, &(int32_t){(int32_t)sizes[i]}, 4);
            memcpy(at + 20, &(int32_t){(int32_t)sizes[i]}, 4);
            at += 25;
        }
        for (i = 0; i < PARTS; i++) {
            memcpy(at, parts[i], sizes[i]);
            at += sizes[i];
        }
        files[FILE_WAD] = wad;
        fileSizes[FILE_WAD] = total;
        if (own) {
            for (i = FILE_TEX; i < FILES; i++) {
                int part = i == FILE_TEX ? TRACK_TEX : TRACK_CHECKPOINTS; /* (the same for every class: raced at its own) */

                fileSizes[i] = own->sizes[part];
                files[i] = SDL_malloc(fileSizes[i]);
                memcpy(files[i], own->parts[part], fileSizes[i]);
            }
        }
        /* track.tex: each face's texture and flags, section by section */
        if (!own) {
            uint8_t *tex = SDL_malloc(sizes[1] / FACE_BYTES * 2 + 1);
            size_t n = 0;

            for (i = 0; i < sectionCount; i++) {
                const uint8_t *s = parts[2] + (size_t)i * SECTION_BYTES;
                int face, first = (int16_t)Be16(s + 142), count = (int16_t)Be16(s + 144);
                int number = (int16_t)Be16(s + 152);
                int gate = 0, g;
                for (g = 0; g < gateCount; g++) gate |= number == gates[g];

                for (face = first; face < first + count && (size_t)(face + 1) * FACE_BYTES <= sizes[1]; face++) {
                    uint8_t flags = parts[1][(size_t)face * FACE_BYTES + 15];

                    if (from64) {
                        flags &= 0x7F; /* (its own gates, which XL's are made in place of; its pits, 0x40, are XL's) */
                    }

                    if (gate && (flags & 1)) {
                        flags |= 0x80; /* CHECKPOINT: on the section's track faces */
                    }
                    tex[n++] = parts[1][(size_t)face * FACE_BYTES + 14];
                    tex[n++] = flags;
                }
            }
            files[FILE_TEX] = tex;
            fileSizes[FILE_TEX] = n;
        }
        for (i = 0; i < 4 && !own; i++) {
            files[FILE_CHK0 + i] = MakeCheckpoints(&fileSizes[FILE_CHK0 + i]);
        }
        /* (a .cmp's count of TIMs: its first four bytes, little-endian) */
        libraryTextures = sizes[4] >= 4 ? (int)(parts[4][0] | parts[4][1] << 8 | parts[4][2] << 16 |
                                                (uint32_t)parts[4][3] << 24)
                                        : 0;
        builtFor = chosen;
    }
    for (i = 0; i < PARTS; i++) {
        SDL_free(parts[i]);
    }
    return ok;
}

/* ---- the original's textures in XL's video memory ----

   The original laid out its scene's and sky's textures (positioned TIMs) over the right of video memory's
   upper half, where XL keeps textures of its own for the whole race (the ships', for one): loaded together
   the two would overwrite each other. So the images go to the same places in the second half of video
   memory (platform/psx/gpu.h: rows 512 on, which XL never uses), keeping the original's layout, and their
   palettes of 16 colours to a block of their own where XL's own scenery would be (x 704 to 895 of the upper rows);
   the others (256 colours) to their own places in the second half as well. The track's tiles (library.cmp) are
   placed by the game itself, as XL's. */

static int LzssBit(const uint8_t *in, size_t length, size_t *at, int *mask, int *rack)
{
    int value;

    if (*mask == 0x80) {
        *rack = *at < length ? in[*at] : 0;
        (*at)++;
    }
    value = *rack & *mask;
    *mask >>= 1;
    if (!*mask) {
        *mask = 0x80;
    }
    return value != 0;
}

static int LzssBits(const uint8_t *in, size_t length, size_t *at, int *mask, int *rack, int count)
{
    int value = 0;

    while (count--) {
        value = value << 1 | LzssBit(in, length, at, mask, rack);
    }
    return value;
}

/* The games' compression (13-bit window, 4-bit lengths), into out (size bytes at most). */
static size_t LzssDecompress(const uint8_t *in, size_t length, uint8_t *out, size_t size)
{
    uint8_t window[8192] = {0};
    size_t at = 0, n = 0;
    int position = 1, mask = 0x80, rack = 0, i;

    while (at <= length) {
        if (LzssBit(in, length, &at, &mask, &rack)) {
            int c = LzssBits(in, length, &at, &mask, &rack, 8);

            if (n < size) {
                out[n++] = (uint8_t)c;
            }
            window[position] = (uint8_t)c;
            position = (position + 1) & 8191;
        } else {
            int from = LzssBits(in, length, &at, &mask, &rack, 13), count;

            if (!from) {
                break;
            }
            count = LzssBits(in, length, &at, &mask, &rack, 4) + 2;
            for (i = 0; i <= count; i++) {
                uint8_t c = window[(from + i) & 8191];

                if (n < size) {
                    out[n++] = c;
                }
                window[position] = c;
                position = (position + 1) & 8191;
            }
        }
    }
    return n;
}

/* The same stream without back references: each byte as it is (a flag bit and eight), then the end. */
static uint8_t *LzssStore(const uint8_t *in, size_t length, size_t *size)
{
    uint8_t *out = SDL_calloc(1, length * 9 / 8 + 8);
    size_t bit = 0;
    size_t i;
    int k;

#define PUT(b) (out[bit >> 3] |= (uint8_t)((b) ? 0x80 >> (bit & 7) : 0), bit++)
    for (i = 0; i < length; i++) {
        PUT(1);
        for (k = 7; k >= 0; k--) {
            PUT((in[i] >> k) & 1);
        }
    }
    for (k = 0; k < 14; k++) {
        PUT(0); /* a reference, at window position 0: the end */
    }
#undef PUT
    *size = (bit + 7) / 8;
    return out;
}

static int16_t Le16(const uint8_t *p)
{
    return (int16_t)(p[0] | p[1] << 8);
}

static void PutLe16(uint8_t *p, int v)
{
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
}

/* A texture sequence (.cmp: a count, the TIMs' sizes, the TIMs compressed) with its positioned TIMs' images in
   the second half of video memory and their palettes in the palette block; *paletteSlot counts the block's. */
static uint8_t *Relocate(const uint8_t *cmp, size_t length, int *paletteSlot, size_t *size)
{
    int count, i;
    size_t total = 0, header, at, packedSize;
    uint8_t *tims, *packed, *out;

    if (length < 4) {
        return NULL;
    }
    count = (int)(cmp[0] | cmp[1] << 8 | cmp[2] << 16 | (uint32_t)cmp[3] << 24);
    header = 4 + (size_t)count * 4;
    if (count <= 0 || count > 4096 || header > length) {
        return NULL;
    }
    for (i = 0; i < count; i++) {
        const uint8_t *s = cmp + 4 + i * 4;

        total += (size_t)(s[0] | s[1] << 8 | s[2] << 16 | (uint32_t)s[3] << 24);
    }
    tims = SDL_malloc(total + 1);
    if (!tims || LzssDecompress(cmp + header, length - header, tims, total) != total) {
        SDL_free(tims);
        return NULL;
    }
    for (i = 0, at = 0; i < count; i++) {
        const uint8_t *s = cmp + 4 + i * 4;
        size_t timSize = (size_t)(s[0] | s[1] << 8 | s[2] << 16 | (uint32_t)s[3] << 24);
        uint8_t *tim = tims + at, *image = tim + 8;
        int flags = tim[4];

        if (timSize >= 20) {
            if (flags & 8) {
                /* the palette block, then the image block */
                uint8_t *clut = tim + 8;
                uint32_t clutLength = (uint32_t)(clut[0] | clut[1] << 8 | clut[2] << 16 | (uint32_t)clut[3] << 24);

                image = clut + clutLength;
                if ((size_t)(image - tims) + 12 <= total && (Le16(image + 4) || Le16(image + 6)) &&
                    Le16(clut + 8) == 16 && Le16(clut + 10) == 1 && *paletteSlot < 12 * 16) {
                    PutLe16(clut + 4, 880 - (*paletteSlot % 12) * 16);
                    PutLe16(clut + 6, *paletteSlot / 12);
                    (*paletteSlot)++;
                } else if ((size_t)(image - tims) + 12 <= total && (Le16(image + 4) || Le16(image + 6))) {
                    /* a palette the block has no room for (256 colours; the block full): in the second half too, at
                       its own place there (gpu.h: a palette's row 512 on; XL's HUD has one of 256 where the
                       original put some of its own) */
                    PutLe16(clut + 6, (Le16(clut + 6) & 0x1FF) + 512);
                }
            }
            if ((size_t)(image - tims) + 12 <= total && (Le16(image + 4) || Le16(image + 6))) {
                PutLe16(image + 6, (Le16(image + 6) & 0x1FF) + 512);
            }
        }
        at += timSize;
    }
    packed = LzssStore(tims, total, &packedSize);
    out = SDL_malloc(header + packedSize);
    memcpy(out, cmp, header);
    memcpy(out + header, packed, packedSize);
    SDL_free(packed);
    SDL_free(tims);
    *size = header + packedSize;
    return out;
}

/* The original's pictures of its circuits (textures/track.cmp: seven 128x74 TIMs of 256 colours, in its circuits'
   order) for the class menu, in the second half of video memory where nothing else is during the menus: the
   images three to a texture page from x 640, the palettes below the last. */
static uint32_t Le32(const uint8_t *p);

static uint8_t *MakePictures(size_t *size)
{
    size_t length, header, total = 0, at, packedSize;
    uint8_t *cmp = ReadOriginal(-1, "track.cmp", &length), *tims, *packed, *out;
    int count, i;

    if (!cmp || length < 4) {
        SDL_free(cmp);
        return NULL;
    }
    count = (int)(cmp[0] | cmp[1] << 8 | cmp[2] << 16 | (uint32_t)cmp[3] << 24);
    header = 4 + (size_t)count * 4;
    if (count <= 0 || count > 16 || header > length) {
        SDL_free(cmp);
        return NULL;
    }
    for (i = 0; i < count; i++) {
        total += Le32(cmp + 4 + i * 4);
    }
    tims = SDL_malloc(total + 1);
    if (!tims || LzssDecompress(cmp + header, length - header, tims, total) != total) {
        SDL_free(tims);
        SDL_free(cmp);
        return NULL;
    }
    for (i = 0, at = 0; i < count; i++) {
        size_t timSize = Le32(cmp + 4 + i * 4);
        uint8_t *tim = tims + at, *image;

        /* (an 8-bit TIM: its palette block, then its image block, 64 of video memory's pixels across) */
        if (timSize < 20 || (tim[4] & 0xF) != 9 || 8 + (size_t)Le32(tim + 8) + 12 > timSize) {
            SDL_free(tims);
            SDL_free(cmp);
            return NULL;
        }
        image = tim + 8 + Le32(tim + 8);
        PutLe16(tim + 8 + 4, 768);
        PutLe16(tim + 8 + 6, 600 + i);
        PutLe16(image + 4, 640 + (i / 3) * 64);
        PutLe16(image + 6, 512 + (i % 3) * 74);
        at += timSize;
    }
    packed = LzssStore(tims, total, &packedSize);
    out = SDL_malloc(header + packedSize);
    memcpy(out, cmp, header);
    memcpy(out + header, packed, packedSize);
    SDL_free(packed);
    SDL_free(tims);
    SDL_free(cmp);
    *size = header + packedSize;
    return out;
}

/* ---- the game's file layer ---- */

int PortOriginalFileInfo(const char *pathname, int *loc, int *size)
{
    const char *name;
    int i;

    if (SDL_strcasestr(pathname, MODELS_NAME)) {
        if (!PortOriginalHasModels()) {
            return 0;
        }
        *loc = VIRTUAL_LOC + FILES * VIRTUAL_SPAN;
        *size = (int)modelsSize;
        return 1;
    }
    if (SDL_strcasestr(pathname, PICTURES_NAME)) {
        if (!PortOriginalHasPictures()) {
            return 0;
        }
        *loc = VIRTUAL_LOC + (FILES + 1) * VIRTUAL_SPAN;
        *size = (int)picturesSize;
        return 1;
    }
    if (chosen < 0 || !guestCount) {
        return 0;
    }
    if (guests[chosen].from == FROM_64 &&
        (SDL_strcasestr(pathname, "\\w64sign.prm") || SDL_strcasestr(pathname, "\\w64sign.cmp"))) {
        int model = SDL_strcasestr(pathname, "\\w64sign.prm") != NULL;
        if (!Build() || !(model ? markerModel : markerTextures)) return 0;
        *loc = VIRTUAL_LOC + (FILES + 2 + !model) * VIRTUAL_SPAN;
        *size = (int)(model ? markerModelSize : markerTexturesSize);
        return 1;
    }
    /* Talon's Reach's folder: ...\track01\NAME */
    name = SDL_strcasestr(pathname, "\\track01\\");
    if (!name) {
        return 0;
    }
    name += 9;
    for (i = 0; i < FILES; i++) {
        if (!SDL_strncasecmp(name, fileNames[i], strlen(fileNames[i]))) {
            if (!Build()) {
                return 0;
            }
            *loc = VIRTUAL_LOC + i * VIRTUAL_SPAN;
            *size = (int)fileSizes[i];
            return 1;
        }
    }
    return 0;
}

int PortOriginalRead(int loc, int sectors, void *buffer)
{
    int file = (loc - VIRTUAL_LOC) / VIRTUAL_SPAN, sector = (loc - VIRTUAL_LOC) % VIRTUAL_SPAN;
    size_t from, length;

    const uint8_t *data;
    size_t size;

    if (loc < VIRTUAL_LOC || file > FILES + 3 || (file < FILES && !files[file]) || (file == FILES && !modelsFile) ||
        (file == FILES + 1 && !picturesFile) || (file == FILES + 2 && !markerModel) ||
        (file == FILES + 3 && !markerTextures)) {
        return 0;
    }
    data = file == FILES + 3 ? markerTextures : file == FILES + 2 ? markerModel :
           file == FILES + 1 ? picturesFile : file == FILES ? modelsFile : files[file];
    size = file == FILES + 3 ? markerTexturesSize : file == FILES + 2 ? markerModelSize :
           file == FILES + 1 ? picturesSize : file == FILES ? modelsSize : fileSizes[file];
    from = (size_t)sector * 2048;
    length = (size_t)sectors * 2048;
    memset(buffer, 0, length);
    if (from < size) {
        memcpy(buffer, data + from, SDL_min(length, size - from));
    }
    return 1;
}

/* ---- Wipeout 64 ----

   The Nintendo 64 game keeps the PlayStation's formats: each of its tracks is a wad (as XL's track.wad: a count,
   then for each file its name, size twice and a flag, then the files) of the same files as XL's, its sections
   XL's records, its textures compressed TIMs. What differs: the scenery comes in three (sceneCom common to all,
   sceneSin for one player, sceneMul for several), made one here, Com then Sin; the TIMs have no places in video
   memory (the N64 has none), so they get places here, in the second half of video memory, palettes too (rows
   512 on, gpu.h); the track's surface is whole 64x64 tiles where XL draws each tile from 21 pieces (4x4 near,
   2x2 at middle distance, one far), so each tile becomes 21 TIMs, windows onto its one image; and its faces
   mark the starting grid (0x40), behind the start line. */

static const char *const parts64[] = {"track.trv", "track.trf", "track.trs", "track.vew", "library.cmp", "library.ttf",
                                      "sceneSin.cmp", "sceneMul.cmp", "sceneCom.cmp", "sky.cmp", "sceneSin.prm",
                                      "sceneMul.prm", "sceneCom.prm", "sky.prm"};
#define PARTS64 ((int)SDL_arraysize(parts64))

static uint32_t Le32(const uint8_t *p)
{
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

static void PutLe32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
    p[2] = (uint8_t)(v >> 16);
    p[3] = (uint8_t)(v >> 24);
}

/* A file of the wad at `at` (NULL when it has none). */
static const uint8_t *WadPart(size_t at, const char *name, size_t *size)
{
    int count, i;
    size_t data;

    if (at + 2 > romSize) {
        return NULL;
    }
    count = rom[at] | rom[at + 1] << 8;
    data = at + 2 + (size_t)count * 25;
    for (i = 0; i < count && data <= romSize; i++) {
        const uint8_t *entry = rom + at + 2 + (size_t)i * 25;
        uint32_t length = Le32(entry + 16);

        if (!strncmp((const char *)entry, name, 16)) {
            if (data + length > romSize) {
                return NULL;
            }
            *size = length;
            return rom + data;
        }
        data += length;
    }
    return NULL;
}

/* A track's wad at `at`: the fourteen files, all there. */
static int IsWad(size_t at)
{
    size_t size;
    int i;

    if (at + 2 > romSize || (rom[at] | rom[at + 1] << 8) != PARTS64) {
        return 0;
    }
    for (i = 0; i < PARTS64; i++) {
        if (strncmp((const char *)rom + at + 2 + (size_t)i * 25, parts64[i], 16) || !WadPart(at, parts64[i], &size)) {
            return 0;
        }
    }
    return 1;
}

static int Wipeout64Track(int index, int *startLine, int *skyY);

static void Wipeout64Guests(void)
{
    int i;

    for (i = 0; i < wadCount && guestCount < (int)SDL_arraysize(guests); i++) {
        Guest *g = &guests[guestCount];

        g->from = FROM_64;
        g->track = i;
        g->name = i < (int)SDL_arraysize(n64Names) ? n64Names[i] : "WIPEOUT 64";
        g->shipClass = 2; /* (Rapier: the pace of Wipeout 64's own races) */
        if (Wipeout64Track(i, &g->startLine, &g->skyY)) {
            guestCount++;
        }
    }
}

void PortWipeout64Close(void)
{
    SDL_free(rom);
    rom = NULL;
    romSize = 0;
    romSource[0] = 0;
    wadCount = 0;
    frontEnd = 0;
    effects = 0;
    raceModels = 0;
    ListGuests();
}

int PortWipeout64Open(const char *path, char *message, int messageSize)
{
    size_t i;

    PortWipeout64Close();
    if (!path || !path[0]) {
        SDL_snprintf(message, (size_t)messageSize, "No Wipeout 64 chosen.");
        return 0;
    }
    rom = SDL_LoadFile(path, &romSize);
    if (!rom || romSize < 0x1000) {
        SDL_snprintf(message, (size_t)messageSize, "%s could not be read.", path);
        PortWipeout64Close();
        return 0;
    }
    /* the cartridge's own byte order (.z64), from the swapped ones of .v64 (in 16 bits) and .n64 (in 32) */
    if (rom[0] == 0x37 && rom[1] == 0x80) {
        for (i = 0; i + 1 < romSize; i += 2) {
            uint8_t t = rom[i];
            rom[i] = rom[i + 1];
            rom[i + 1] = t;
        }
    } else if (rom[0] == 0x40 && rom[1] == 0x12) {
        for (i = 0; i + 3 < romSize; i += 4) {
            uint8_t a = rom[i], b = rom[i + 1];
            rom[i] = rom[i + 3];
            rom[i + 1] = rom[i + 2];
            rom[i + 2] = b;
            rom[i + 3] = a;
        }
    }
    if (rom[0] != 0x80 || rom[1] != 0x37 || SDL_strncasecmp((const char *)rom + 0x20, "WIPEOUT 64", 10)) {
        SDL_snprintf(message, (size_t)messageSize, "That is not Wipeout 64 (a Nintendo 64 cartridge image: .z64, .n64 or .v64).");
        PortWipeout64Close();
        return 0;
    }
    /* the wads: found by their first file's name (the menus' by its own) */
    for (i = 2; i + 12 < romSize; i++) {
        size_t size;

        if (rom[i] == 't' && wadCount < MAX_WADS && !memcmp(rom + i, "track.trv", 10) && IsWad(i - 2)) {
            wads[wadCount++] = i - 2;
        } else if (rom[i] == 'f' && !frontEnd && !memcmp(rom + i, "frntEnd.cmp", 12) && WadPart(i - 2, "models.prm", &size)) {
            frontEnd = i - 2;
        } else if (rom[i] == 't' && !effects && !memcmp(rom + i, "turbSin.cmp", 12) && WadPart(i - 2, "steam.cmp", &size)) {
            effects = i - 2;
        } else if (rom[i] == 'p' && !raceModels && !memcmp(rom + i, "pit.cmp", 8) && WadPart(i - 2, "pit.prm", &size)) {
            raceModels = i - 2;
        }
    }
    if (!wadCount) {
        SDL_snprintf(message, (size_t)messageSize, "No tracks found in that copy of Wipeout 64.");
        PortWipeout64Close();
        return 0;
    }
    SDL_strlcpy(romSource, path, sizeof(romSource));
    ListGuests();
    SDL_snprintf(message, (size_t)messageSize, "Wipeout 64's %d tracks found.", wadCount);
    return wadCount;
}

const char *PortWipeout64Source(void)
{
    return romSource;
}

int PortWipeout64TrackCount(void)
{
    OpenSettings();
    return wadCount;
}

/* A track's start line (the section after its starting grid, in XL's numbers) and sky height: none here, the
   game places Wipeout 64's sky by the sky's model (PortOriginalPlaceSky; Wipeout 64's own heights are in its code,
   not its data). */
static int Wipeout64Track(int index, int *startLine, int *skyY)
{
    size_t trsSize, trfSize, trvSize;
    const uint8_t *sections = WadPart(wads[index], "track.trs", &trsSize);
    const uint8_t *faces = WadPart(wads[index], "track.trf", &trfSize);
    const uint8_t *vertices = WadPart(wads[index], "track.trv", &trvSize);
    int count = (int)(trsSize / SECTION_BYTES), *numbers, i, found = 0;
    int vertexCount = (int)(trvSize / 16);

    if (!sections || !faces || !vertices || count < 3 || !vertexCount) {
        return 0;
    }
    numbers = SDL_malloc(sizeof(int) * (size_t)count * 2);
    Number(sections, count, numbers);
    /* the grid's sections: those with faces marked 0x40; the line, after the last of them */
    for (i = 0; i < count; i++) {
        int first = (int16_t)Be16(sections + (size_t)i * SECTION_BYTES + 142);
        int n = (int16_t)Be16(sections + (size_t)i * SECTION_BYTES + 144), face, grid = 0;

        for (face = first; face < first + n && (size_t)(face + 1) * FACE_BYTES <= trfSize; face++) {
            grid |= faces[(size_t)face * FACE_BYTES + 15] & 0x40;
        }
        numbers[count + i] = grid != 0;
    }
    *startLine = 0;
    for (i = 0; i < count && !found; i++) {
        int next = FIELD32(i, 8);

        if (numbers[count + i] && next >= 0 && next < count && !numbers[count + next]) {
            *startLine = numbers[next];
            found = 1;
        }
    }
    SDL_free(numbers);
    *skyY = 0;
    return found;
}

/* ---- Wipeout 64's textures ---- */

typedef struct TimList {
    uint8_t **tims;
    size_t *sizes;
    int count;
} TimList;

static void TimAdd(TimList *list, uint8_t *tim, size_t size)
{
    list->tims = SDL_realloc(list->tims, sizeof(uint8_t *) * (size_t)(list->count + 1));
    list->sizes = SDL_realloc(list->sizes, sizeof(size_t) * (size_t)(list->count + 1));
    list->tims[list->count] = tim;
    list->sizes[list->count++] = size;
}

static void TimFree(TimList *list)
{
    int i;

    for (i = 0; i < list->count; i++) {
        SDL_free(list->tims[i]);
    }
    SDL_free(list->tims);
    SDL_free(list->sizes);
    memset(list, 0, sizeof(*list));
}

/* A texture sequence's TIMs (each a copy of its own), added to the list. */
static int Unpack(const uint8_t *cmp, size_t length, TimList *list)
{
    int count, i;
    size_t total = 0, header, at = 0;
    uint8_t *all;

    if (length < 4) {
        return 0;
    }
    count = (int)Le32(cmp);
    header = 4 + (size_t)count * 4;
    if (count <= 0 || count > 4096 || header > length) {
        return 0;
    }
    for (i = 0; i < count; i++) {
        total += Le32(cmp + 4 + i * 4);
    }
    all = SDL_malloc(total + 1);
    if (LzssDecompress(cmp + header, length - header, all, total) != total) {
        SDL_free(all);
        return 0;
    }
    for (i = 0; i < count; i++) {
        size_t size = Le32(cmp + 4 + i * 4);
        uint8_t *tim = SDL_malloc(size);

        memcpy(tim, all + at, size);
        TimAdd(list, tim, size);
        at += size;
    }
    SDL_free(all);
    return 1;
}

/* The list as a texture sequence (stored, not compressed). */
static uint8_t *Pack(const TimList *list, size_t *size)
{
    size_t total = 0, header = 4 + (size_t)list->count * 4, packedSize, at = 0;
    uint8_t *all, *packed, *out;
    int i;

    for (i = 0; i < list->count; i++) {
        total += list->sizes[i];
    }
    all = SDL_malloc(total + 1);
    for (i = 0; i < list->count; i++) {
        memcpy(all + at, list->tims[i], list->sizes[i]);
        at += list->sizes[i];
    }
    packed = LzssStore(all, total, &packedSize);
    out = SDL_malloc(header + packedSize);
    PutLe32(out, (uint32_t)list->count);
    for (i = 0; i < list->count; i++) {
        PutLe32(out + 4 + i * 4, (uint32_t)list->sizes[i]);
    }
    memcpy(out + header, packed, packedSize);
    SDL_free(packed);
    SDL_free(all);
    *size = header + packedSize;
    return out;
}

/* A texture sequence of the port's own tracks (a count, the sizes, the TIMs) as the game's. */
static uint8_t *PackPictures(const uint8_t *in, size_t *size)
{
    TimList list = {0};
    uint8_t *out;
    int count = (int)Le32(in), i;
    size_t at = 4 + (size_t)count * 4;

    list.count = count;
    list.tims = SDL_malloc(sizeof(uint8_t *) * (size_t)(count + 1));
    list.sizes = SDL_malloc(sizeof(size_t) * (size_t)(count + 1));
    for (i = 0; i < count; i++) {
        list.tims[i] = (uint8_t *)in + at; /* (only read) */
        list.sizes[i] = Le32(in + 4 + i * 4);
        at += list.sizes[i];
    }
    out = Pack(&list, size);
    SDL_free(list.tims);
    SDL_free(list.sizes);
    return out;
}

/* Places in the second half of video memory: images page by page (64 pixels of video memory across, 256 rows,
   as a texture page holds them), shelf by shelf; palettes in a block of their own at the bottom right (x 768 on,
   rows 768 on), the 16-colour ones from its top, the 256-colour ones from its bottom. */
typedef struct Layout {
    int page, shelfX, shelfY, shelfH;
    int small, large;           /* palettes placed */
    uint8_t (*palettes)[512];   /* ... their colours, to place each different one once */
    int *paletteX, *paletteY, *paletteSize, paletteCount;
} Layout;
#define PALETTE_X 768
#define PALETTE_Y (512 + 256)
#define IMAGE_PAGES 28          /* (the last four hold the palettes) */

static int PlaceImage(Layout *l, int w, int h, int *x, int *y)
{
    if (w > 64 || h > 256) {
        return 0;
    }
    if (l->shelfX + w > 64) {
        l->shelfY += l->shelfH;
        l->shelfX = l->shelfH = 0;
    }
    if (l->shelfY + h > 256) {
        l->page++;
        l->shelfX = l->shelfY = l->shelfH = 0;
    }
    while (PortSaturnDisc() && l->page % 16 >= 3 && l->page % 16 <= 5) {
        l->page++; /* (x 192-383: the Saturn's ships and other models kept for the whole game, saturn_models.c) */
    }
    if (l->page >= IMAGE_PAGES) {
        return 0;
    }
    *x = (l->page % 16) * 64 + l->shelfX;
    *y = 512 + (l->page / 16) * 256 + l->shelfY;
    l->shelfX += w;
    l->shelfH = SDL_max(l->shelfH, h);
    return 1;
}

static int PlacePalette(Layout *l, const uint8_t *colours, int count, int own, int *x, int *y)
{
    int i;

    for (i = 0; i < l->paletteCount && !own; i++) {
        if (l->paletteSize[i] == count && !memcmp(l->palettes[i], colours, (size_t)count * 2)) {
            *x = l->paletteX[i];
            *y = l->paletteY[i];
            return 1;
        }
    }
    if (count == 16) {
        *x = PALETTE_X + (l->small % 16) * 16;
        *y = PALETTE_Y + l->small / 16;
        l->small++;
    } else {
        *x = PALETTE_X;
        *y = 1023 - l->large;
        l->large++;
    }
    if (PALETTE_Y + (l->small + 15) / 16 > 1023 - l->large + 1) {
        return 0; /* (the block is full) */
    }
    if (own) {
        return 1; /* (one that changes: not for others to share) */
    }
    l->palettes = SDL_realloc(l->palettes, sizeof(*l->palettes) * (size_t)(l->paletteCount + 1));
    l->paletteX = SDL_realloc(l->paletteX, sizeof(int) * (size_t)(l->paletteCount + 1));
    l->paletteY = SDL_realloc(l->paletteY, sizeof(int) * (size_t)(l->paletteCount + 1));
    l->paletteSize = SDL_realloc(l->paletteSize, sizeof(int) * (size_t)(l->paletteCount + 1));
    memcpy(l->palettes[l->paletteCount], colours, (size_t)count * 2);
    l->paletteX[l->paletteCount] = *x;
    l->paletteY[l->paletteCount] = *y;
    l->paletteSize[l->paletteCount++] = count;
    return 1;
}

static void LayoutFree(Layout *l)
{
    SDL_free(l->palettes);
    SDL_free(l->paletteX);
    SDL_free(l->paletteY);
    SDL_free(l->paletteSize);
}

/* A TIM's palette and image blocks (4- or 8-bit, with a palette): NULL when it is not such a TIM. */
static uint8_t *TimBlocks(uint8_t *tim, size_t size, uint8_t **image)
{
    uint8_t *clut = tim + 8;
    uint32_t clutLength;

    if (size < 20 || !(tim[4] & 8) || (tim[4] & 7) > 1) {
        return NULL;
    }
    clutLength = Le32(clut);
    if (clutLength < 12 || 8 + (size_t)clutLength + 12 > size) {
        return NULL;
    }
    *image = clut + clutLength;
    if ((size_t)(*image - tim) + 12 + (size_t)Le16(*image + 8) * Le16(*image + 10) * 2 > size) {
        return NULL;
    }
    return clut;
}

/* Each TIM of the list given places for its image and palette (a palette of its own for those `own` marks). */
static int PlaceTims(Layout *l, TimList *list, const int *own)
{
    int i, x, y;

    for (i = 0; i < list->count; i++) {
        uint8_t *image, *clut = TimBlocks(list->tims[i], list->sizes[i], &image);

        if (!clut || !PlaceImage(l, Le16(image + 8), Le16(image + 10), &x, &y)) {
            return 0;
        }
        list->tims[i][4] &= 0x0F; /* (the N64's own flags above the mode) */
        PutLe16(image + 4, x);
        PutLe16(image + 6, y);
        if (!PlacePalette(l, clut + 12, Le16(clut + 8), own && own[i], &x, &y)) {
            return 0;
        }
        PutLe16(clut + 4, x);
        PutLe16(clut + 6, y);
    }
    return 1;
}

/* A TIM of part of an image: w x h of video memory's pixels from (fromX, fromY) of the image, at (x, y). */
static uint8_t *Window(const uint8_t *clut, const uint8_t *image, int fromX, int fromY, int w, int h, int x, int y,
                       int flags, size_t *size)
{
    uint32_t clutLength = Le32(clut), imageLength = 12 + (uint32_t)(w * h * 2);
    int imageW = Le16(image + 8), row;
    uint8_t *tim;

    *size = 8 + clutLength + imageLength;
    tim = SDL_calloc(1, *size);
    tim[0] = 0x10;
    tim[4] = (uint8_t)flags;
    memcpy(tim + 8, clut, clutLength);
    PutLe32(tim + 8 + clutLength, imageLength);
    PutLe16(tim + 8 + clutLength + 4, x);
    PutLe16(tim + 8 + clutLength + 6, y);
    PutLe16(tim + 8 + clutLength + 8, w);
    PutLe16(tim + 8 + clutLength + 10, h);
    for (row = 0; row < h; row++) {
        memcpy(tim + 8 + clutLength + 12 + (size_t)row * w * 2, image + 12 + ((size_t)(fromY + row) * imageW + fromX) * 2,
               (size_t)w * 2);
    }
    return tim;
}

/* The track's surface tiles as XL's: for each, 16 near pieces (4x4), 4 middle (2x2) and the whole tile far, all
   windows onto its one image; and the template file (library.ttf) naming them. */
static int MakeLibrary(const uint8_t *cmp, size_t length, Layout *l, uint8_t **library, size_t *librarySize,
                       uint8_t **templates, size_t *templatesSize)
{
    TimList tiles = {0}, pieces = {0};
    int t, k, ok = Unpack(cmp, length, &tiles) && PlaceTims(l, &tiles, NULL);

    *templates = SDL_malloc((size_t)(tiles.count ? tiles.count : 1) * 21 * 2);
    for (t = 0; ok && t < tiles.count; t++) {
        uint8_t *image, *clut = TimBlocks(tiles.tims[t], tiles.sizes[t], &image);
        int w = Le16(image + 8), h = Le16(image + 10), x = Le16(image + 4), y = Le16(image + 6);
        size_t size;

        for (k = 0; k < 21; k++) {
            int across = k < 16 ? 4 : k < 20 ? 2 : 1, n = k < 16 ? k : k < 20 ? k - 16 : 0;
            int pw = w / across, ph = h / across, px = (n % across) * pw, py = (n / across) * ph;
            uint8_t *piece;

            if (w % 4 || h % 4) {
                pw = w;
                ph = h;
                px = py = 0;
            }
            piece = Window(clut, image, px, py, pw, ph, x + px, y + py, tiles.tims[t][4], &size);
            TimAdd(&pieces, piece, size); /* (size only once Window has set it: the order a call's arguments
                                             are worked out in is the compiler's, and GCC's is the other way) */
            PutBe16(*templates + ((size_t)t * 21 + k) * 2, t * 21 + k);
        }
    }
    *templatesSize = (size_t)tiles.count * 21 * 2;
    *library = ok ? Pack(&pieces, librarySize) : NULL;
    TimFree(&tiles);
    TimFree(&pieces);
    return ok;
}

/* ---- Wipeout 64's animated scenery ----

   Its fans, steam, lava and flames are texture sequences in a wad of their own (with its turbo pads' and other
   pictures), each picture with a palette of its own. A track's scene has a sequence's first picture, and the race
   shows the others over it in turn (PortOriginalAnimate), so that texture is given a palette no other shares. The
   pace is in game frames per picture. */

static const struct {
    const char *name;
    int period;
} effects64[] = {{"fan.cmp", 1}, {"steam.cmp", 2}, {"lava.cmp", 2}, {"flame.cmp", 3}};

typedef struct Animation {
    int scene;          /* the scene's TIM it shows on */
    int period;
    TimList pictures;   /* placed where that TIM is */
} Animation;
static Animation animations[SDL_arraysize(effects64)];
static int animationCount;

static void FreeAnimations(void)
{
    int i;

    for (i = 0; i < animationCount; i++) {
        TimFree(&animations[i].pictures);
    }
    animationCount = 0;
}

/* The sequences whose first picture is one of the scene's TIMs (marked in own: they get palettes of their own). */
static void FindAnimations(TimList *scene, int *own)
{
    int e, i;

    FreeAnimations();
    for (e = 0; e < (int)SDL_arraysize(effects64); e++) {
        size_t size;
        const uint8_t *cmp = effects ? WadPart(effects, effects64[e].name, &size) : NULL;
        TimList pictures = {0};
        uint8_t *first = NULL, *image;

        if (cmp && Unpack(cmp, size, &pictures) && pictures.count) {
            TimBlocks(pictures.tims[0], pictures.sizes[0], &first);
        }
        for (i = 0; first && i < scene->count; i++) {
            if (TimBlocks(scene->tims[i], scene->sizes[i], &image) && Le32(image) == Le32(first) &&
                !memcmp(image + 8, first + 8, Le32(first) - 8)) {
                break;
            }
        }
        if (!first || i == scene->count) {
            TimFree(&pictures);
            continue;
        }
        own[i] = 1;
        animations[animationCount].scene = i;
        animations[animationCount].period = effects64[e].period;
        /* Sokana updates steam every frame; Terafumos updates it every other frame. */
        if (e == 1 && chosen >= 0 && guests[chosen].track == 2) animations[animationCount].period = 1;
        animations[animationCount++].pictures = pictures;
    }
}

/* ... once the scene is placed: each picture where its TIM is (the pictures after one of another size dropped). */
static void PlaceAnimations(TimList *scene)
{
    int i, k;

    for (i = 0; i < animationCount; i++) {
        Animation *a = &animations[i];
        uint8_t *sceneImage, *sceneClut = TimBlocks(scene->tims[a->scene], scene->sizes[a->scene], &sceneImage);

        for (k = 0; k < a->pictures.count; k++) {
            uint8_t *image, *clut = TimBlocks(a->pictures.tims[k], a->pictures.sizes[k], &image);

            if (!clut || Le32(clut) != Le32(sceneClut) || Le32(image) != Le32(sceneImage) ||
                memcmp(image + 8, sceneImage + 8, 4)) {
                break;
            }
            memcpy(clut + 4, sceneClut + 4, 4);
            memcpy(image + 4, sceneImage + 4, 4);
        }
        while (a->pictures.count > k) {
            SDL_free(a->pictures.tims[--a->pictures.count]);
        }
    }
}

void PortOriginalAnimate(int tick)
{
    int i;

    if (builtFor < 0 || builtFor != chosen || guests[chosen].from != FROM_64) {
        return;
    }
    for (i = 0; i < animationCount; i++) {
        const Animation *a = &animations[i];
        int k = tick / a->period % a->pictures.count;
        uint8_t *image, *clut = TimBlocks(a->pictures.tims[k], a->pictures.sizes[k], &image);
        RECT rect;

        if (tick % a->period) {
            continue;
        }
        rect.x = (short)Le16(clut + 4);
        rect.y = (short)Le16(clut + 6);
        rect.w = (short)Le16(clut + 8);
        rect.h = (short)Le16(clut + 10);
        LoadImage(&rect, (u_long *)(clut + 12));
        rect.x = (short)Le16(image + 4);
        rect.y = (short)Le16(image + 6);
        rect.w = (short)Le16(image + 8);
        rect.h = (short)Le16(image + 10);
        LoadImage(&rect, (u_long *)(image + 12));
    }
}

/* The ROM keeps the old cube model with texture 0 and 128-pixel UVs. Its sky
   pictures are 56x36 tiles, in lower/upper pairs. Rebind the cube's twelve
   horizontal segments to the six panorama columns, splitting each tile in half.
   The remaining pictures are not part of that panorama. */
static int Wipeout64Sky(uint8_t *model, size_t size, const TimList *sky)
{
    int vertices, primitives, radius = 0, i, j;
    size_t start;
    uint8_t *image;
    int width, height;

    if (size < 144 || sky->count < 12 || !TimBlocks(sky->tims[0], sky->sizes[0], &image)) return 0;
    vertices = Be16(model + 16);
    primitives = Be16(model + 32);
    start = 144 + (size_t)vertices * 8;
    if (vertices != 36 || primitives != 24 || start + (size_t)primitives * 44 > size) return 0;
    width = Le16(image + 8) * 2;
    height = Le16(image + 10);
    for (i = 0; i < vertices; i++) {
        int x = (int16_t)Be16(model + 144 + i * 8);
        if (SDL_abs(x) > radius) radius = SDL_abs(x);
    }
    if (!radius || width < 2 || width > 256 || height > 256) return 0;
    for (i = 0; i < primitives; i++) {
        uint8_t *poly = model + start + i * 44;
        int x[4], y[4], z[4], along[4], sumX = 0, sumY = 0, sumZ = 0;
        int face, column, segment, middle, minY = 32767, sum = 0;
        if (Be16(poly) != 8) return 0; /* GT4 */
        for (j = 0; j < 4; j++) {
            int v = Be16(poly + 4 + j * 2);
            const uint8_t *point;
            if (v >= vertices) return 0;
            point = model + 144 + v * 8;
            x[j] = (int16_t)Be16(point);
            y[j] = (int16_t)Be16(point + 2);
            z[j] = (int16_t)Be16(point + 4);
            sumX += x[j]; sumY += y[j]; sumZ += z[j];
            if (y[j] < minY) minY = y[j];
        }
        face = sumX == radius * 4 ? 0 : sumZ == radius * 4 ? 1 : sumX == -radius * 4 ? 2 : 3;
        for (j = 0; j < 4; j++) {
            along[j] = face == 0 ? z[j] : face == 1 ? -x[j] : face == 2 ? -z[j] : x[j];
            sum += along[j];
        }
        column = (sum + radius * 4) * 3 / (radius * 8);
        segment = face * 3 + column;
        middle = sum / 4;
        PutBe16(poly + 12, (segment / 2) * 2 + (sumY < 0));
        for (j = 0; j < 4; j++) {
            poly[18 + j * 2] = (uint8_t)((segment % 2) * (width / 2) + (along[j] > middle ? width / 2 - 1 : 0));
            poly[19 + j * 2] = (uint8_t)(y[j] == minY ? 0 : height - 1);
        }
    }
    return 1;
}

/* XL's ten files of a Wipeout 64 track. */
static int Wipeout64Parts(int index, uint8_t **parts, size_t *sizes)
{
    static const char *const copied[] = {"track.trv", "track.trf", "track.trs", "track.vew"};
    size_t at = wads[index], size, comSize, sinSize;
    Layout layout = {0};
    TimList scene = {0}, sky = {0};
    const uint8_t *data, *com, *sin;
    int i, comCount, ok = 1, *own;

    for (i = 0; i < 4; i++) {
        data = WadPart(at, copied[i], &size);
        parts[i] = SDL_malloc(size + 1);
        memcpy(parts[i], data, size);
        sizes[i] = size;
    }
    data = WadPart(at, "library.cmp", &size);
    ok = MakeLibrary(data, size, &layout, &parts[4], &sizes[4], &parts[5], &sizes[5]);
    /* the scenery: common, then for one player */
    com = WadPart(at, "sceneCom.cmp", &comSize);
    sin = WadPart(at, "sceneSin.cmp", &sinSize);
    ok = ok && Unpack(com, comSize, &scene);
    comCount = scene.count;
    ok = ok && Unpack(sin, sinSize, &scene);
    own = ok ? SDL_calloc((size_t)scene.count, sizeof(int)) : NULL;
    if (own) {
        FindAnimations(&scene, own);
    }
    ok = ok && PlaceTims(&layout, &scene, own);
    if (ok) {
        PlaceAnimations(&scene);
    }
    SDL_free(own);
    data = WadPart(at, "sky.cmp", &size);
    ok = ok && Unpack(data, size, &sky) && PlaceTims(&layout, &sky, NULL);
    if (ok) {
        parts[6] = Pack(&scene, &sizes[6]);
        parts[7] = Pack(&sky, &sizes[7]);
        com = WadPart(at, "sceneCom.prm", &comSize);
        sin = WadPart(at, "sceneSin.prm", &sinSize);
        parts[8] = SDL_malloc(comSize + sinSize + 1);
        memcpy(parts[8], com, comSize);
        memcpy(parts[8] + comSize, sin, sinSize);
        sizes[8] = comSize + sinSize;
        ok = PortPrmShiftTextures((char *)parts[8] + comSize, (int)sinSize, comCount);
        data = WadPart(at, "sky.prm", &size);
        parts[9] = SDL_malloc(size + 1);
        memcpy(parts[9], data, size);
        sizes[9] = size;
        ok = ok && Wipeout64Sky(parts[9], sizes[9], &sky);
    }
    if (ok) {
        TimList signs = {0};
        data = raceModels ? WadPart(raceModels, "pit.cmp", &size) : NULL;
        ok = data && Unpack(data, size, &signs) && PlaceTims(&layout, &signs, NULL);
        if (ok) {
            markerTextures = Pack(&signs, &markerTexturesSize);
            data = WadPart(raceModels, "pit.prm", &markerModelSize);
            ok = data != NULL;
            if (ok) {
                markerModel = SDL_malloc(markerModelSize);
                memcpy(markerModel, data, markerModelSize);
            }
        }
        TimFree(&signs);
    }
    if (!ok) {
        fprintf(stderr, "Wipeout 64: %s's textures or scenery could not be made XL's\n", guests[chosen].name);
    }
    TimFree(&scene);
    TimFree(&sky);
    LayoutFree(&layout);
    return ok;
}

/* ---- the games' compression, for others (region.c) ---- */

size_t PortLzssDecompress(const uint8_t *in, size_t length, uint8_t *out, size_t size)
{
    return LzssDecompress(in, length, out, size);
}

uint8_t *PortLzssStore(const uint8_t *in, size_t length, size_t *size)
{
    return LzssStore(in, length, size);
}
