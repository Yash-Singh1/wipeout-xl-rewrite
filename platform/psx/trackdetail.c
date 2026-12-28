/* Smooth track detail (trackdetail.h): which texture each packet of the track draws, and the finest version of each
   texture put together from its 16 tiles in video memory, or from their replacements in the HD texture pack. */
#include <SDL3/SDL.h>
#include <string.h>

#include "functions.h"
#include "../hdtex.h"
#include "../settings.h"
#include "gpu.h"
#include "trackasm.h"
#include "trackdetail.h"

#define TILES 16
#define TILE_TEXELS 32 /* the game's; Wipeout 64's tracks have 16 (platform/original.c), drawn as large */
#define TILE_WORDS (TILE_TEXELS + 1) /* of a row of a tile at most (16-bit colours; a tile may start within a word) */

/* The packets drawn last, by their addresses. The same memory is used again for other packets: `words` is what this
   one says of its texture (page, palette, two corners' coordinates), checked when it is looked up. */
#define PACKET_SLOTS 16384
#define PACKET_TRIES 16
static struct {
    const void *packet;
    uint32_t    words[2];
    TrackTile   tile;
} packets[PACKET_SLOTS];

static struct {
    int      used, made;
    Tile     tiles[TILES];
    HdTexHit hits[TILES]; /* the HD textures' (image -1: none, or not decoded yet) */
    int      waiting;     /* one is being decoded */
    uint16_t source[TILES][TILE_TEXELS][TILE_WORDS], palette[TILES][256]; /* what it was made from */
} textures[GPU_TRACK_TEXTURES];
static unsigned madeEpoch;
static int madeSize; /* a texture's pixels across (0: none made) */
static int madeHd;

static unsigned Slot(const void *packet)
{
    return (unsigned)(((uint64_t)(uintptr_t)packet * UINT64_C(0x9e3779b97f4a7c15)) >> 50); /* (14 bits) */
}

void PortTrackTile(const void *packet, const void *surface, int texture, int mirrored, int x, int y, int size)
{
    const POLY_FT4 *poly = packet;
    const Surface  *from = surface;
    unsigned        slot = Slot(packet);
    int             n;

    if (texture < 0 || texture >= GPU_TRACK_TEXTURES) {
        return;
    }
    for (n = 0; n < PACKET_TRIES && packets[slot].packet && packets[slot].packet != packet; n++) {
        slot = (slot + 1) % PACKET_SLOTS;
    }
    packets[slot].packet = packet;
    memcpy(&packets[slot].words[0], &poly->u0, 4);
    memcpy(&packets[slot].words[1], &poly->u1, 4);
    packets[slot].tile = (TrackTile){texture, mirrored, x, y, size};
    if (!textures[texture].used || memcmp(textures[texture].tiles, from->high, sizeof(from->high))) {
        memcpy(textures[texture].tiles, from->high, sizeof(from->high));
        textures[texture].used = 1;
        textures[texture].made = 0;
    }
}

int TrackDetailFind(const uint32_t *w, TrackTile *out)
{
    const void     *packet = w - 1;
    const POLY_FT4 *poly = packet;
    unsigned        slot = Slot(packet);
    int             n;

    if (portSettings.consoleTrackDetail) {
        return 0;
    }
    for (n = 0; n <= PACKET_TRIES && packets[slot].packet; n++, slot = (slot + 1) % PACKET_SLOTS) {
        if (packets[slot].packet == packet) {
            if (memcmp(&packets[slot].words[0], &poly->u0, 4) || memcmp(&packets[slot].words[1], &poly->u1, 4)) {
                return 0;
            }
            *out = packets[slot].tile;
            return 1;
        }
    }
    return 0;
}

static uint16_t Word(int x, int y)
{
    return y & 512 ? psxVramHigh[y & 511][x & 1023] : psxVram[y & 511][x & 1023];
}

/* Where a tile is in video memory. */
typedef struct TilePage {
    int pageX, pageY, depth, clutX, clutY;
    int shift;        /* texels in a word, as a power of two */
    int left, top;    /* its first column and row */
    int turned;       /* its rows run down the page */
    int across, down; /* texels along its rows, and rows */
} TilePage;

/* The texels from one corner's coordinate to another's, which is the last texel's or the one after it. */
static int Texels(int from, int to)
{
    int length = SDL_abs(to - from);

    return SDL_clamp(length + (length & 1), 1, TILE_TEXELS);
}

static TilePage PageOf(const Tile *tile)
{
    TilePage p;

    p.pageX = (tile->tsb & 15) * 64;
    p.pageY = ((tile->tsb >> 4) & 1) * 256 + ((tile->tsb >> 11) & 1) * 512;
    p.depth = (tile->tsb >> 7) & 3;
    p.clutX = (tile->cba & 63) * 16;
    p.clutY = (tile->cba >> 6) & 1023;
    p.shift = p.depth == 0 ? 2 : p.depth == 1 ? 1 : 0;
    p.left = SDL_min(tile->u0, SDL_min(tile->u1, tile->u2));
    p.top = SDL_min(tile->v0, SDL_min(tile->v1, tile->v2));
    p.turned = tile->u0 == tile->u1;
    p.across = Texels(p.turned ? tile->v0 : tile->u0, p.turned ? tile->v1 : tile->u1);
    p.down = Texels(p.turned ? tile->u0 : tile->v0, p.turned ? tile->u2 : tile->v2);
    return p;
}

/* Copies what the texture is made from out of video memory: whether it differs from what it was made from. */
static int SourceChanged(int texture)
{
    int t, y, x, changed = 0;

    for (t = 0; t < TILES; t++) {
        TilePage p = PageOf(&textures[texture].tiles[t]);
        int      words = (TILE_TEXELS >> p.shift) + 1, colours = p.depth == 0 ? 16 : p.depth == 1 ? 256 : 0;

        for (y = 0; y < TILE_TEXELS; y++) {
            uint16_t *row = textures[texture].source[t][y];

            for (x = 0; x < words; x++) {
                uint16_t word = Word(p.pageX + (p.left >> p.shift) + x, p.pageY + p.top + y);

                changed |= row[x] ^ word;
                row[x] = word;
            }
        }
        for (x = 0; x < colours; x++) {
            uint16_t word = Word(p.clutX + x, p.clutY);

            changed |= textures[texture].palette[t][x] ^ word;
            textures[texture].palette[t][x] = word;
        }
    }
    return changed != 0;
}

/* The HD textures' images for the tiles looked up again: whether any is another than the texture was made with. */
static int ReplacementsChanged(int texture)
{
    int t, changed = 0;

    textures[texture].waiting = 0;
    for (t = 0; t < TILES; t++) {
        const Tile *tile = &textures[texture].tiles[t];
        TilePage    p = PageOf(tile);
        HdTexHit    hit;
        int         w, h;

        memset(&hit, 0, sizeof(hit));
        if (!HdTexActive() ||
            !HdTexFind(p.pageX, p.pageY, p.depth, p.clutX, p.clutY, (float)p.left, (float)p.top,
                       (float)(p.left + (p.turned ? p.down : p.across)),
                       (float)(p.top + (p.turned ? p.across : p.down)), &hit)) {
            memset(&hit, 0, sizeof(hit));
            hit.image = -1;
        } else if (!HdTexImage(hit.image, &w, &h)) {
            memset(&hit, 0, sizeof(hit));
            hit.image = -1;
            textures[texture].waiting = 1;
        }
        if (memcmp(&hit, &textures[texture].hits[t], sizeof(hit))) {
            textures[texture].hits[t] = hit;
            changed = 1;
        }
    }
    return changed;
}

/* Where pixel i of `size` along an edge of `texels` texels starts, from one corner's coordinate to another's: in
   parts of a texel, `size` of them to one (a pixel is `texels` parts wide). */
static int Along(int from, int to, int texels, int i, int size)
{
    if (to >= from) {
        return from * size + i * texels;
    }
    return (from + ((from - to) & 1)) * size - (i + 1) * texels;
}

static uint32_t Texel(int texture, int t, const TilePage *p, int u, int v)
{
    int      column = u - (p->left >> p->shift << p->shift);
    unsigned word = textures[texture].source[t][SDL_clamp(v - p->top, 0, TILE_TEXELS - 1)][column >> p->shift];

    if (p->depth == 0) {
        word = textures[texture].palette[t][word >> ((column & 3) * 4) & 15];
    } else if (p->depth == 1) {
        word = textures[texture].palette[t][word >> ((column & 1) * 8) & 255];
    }
    return word ? (word & 31) << 3 | (word >> 5 & 31) << 11 | (word >> 10 & 31) << 19 | 0xFF000000u : 0;
}

/* The replacement's pixels from fromU, fromV on (in parts of a texel, `size` to one; width x height of them),
   averaged; 0 where it has none. */
static int Replacement(const HdTexHit *hit, const uint8_t *pixels, int w, int h, int fromU, int fromV, int width,
                       int height, int size, uint32_t *out)
{
    int64_t left = fromU - (int64_t)hit->x * size, top = fromV - (int64_t)hit->y * size;
    int64_t across = (int64_t)hit->nameW * size, down = (int64_t)hit->nameH * size;
    int     x0, y0, x1, y1, x, y, sum[4] = {0, 0, 0, 0}, count = 0;

    if (left < 0 || top < 0 || left >= (int64_t)hit->w * size || top >= (int64_t)hit->h * size) {
        return 0;
    }
    left += (int64_t)hit->srcX * size;
    top += (int64_t)hit->srcY * size;
    x0 = SDL_clamp((int)(left * w / across), 0, w - 1);
    y0 = SDL_clamp((int)(top * h / down), 0, h - 1);
    x1 = SDL_clamp((int)((left + width) * w / across), x0 + 1, w);
    y1 = SDL_clamp((int)((top + height) * h / down), y0 + 1, h);
    for (y = y0; y < y1; y++) {
        for (x = x0; x < x1; x++, count++) {
            const uint8_t *pixel = pixels + ((size_t)y * w + x) * 4;

            if (pixel[3] >= 64) { /* (128: semi-transparent, which the track's opaque faces are not) */
                sum[0] += pixel[0];
                sum[1] += pixel[1];
                sum[2] += pixel[2];
                sum[3] += 255;
            }
        }
    }
    *out = (uint32_t)(sum[0] / count) | (uint32_t)(sum[1] / count) << 8 | (uint32_t)(sum[2] / count) << 16 |
           (uint32_t)(sum[3] / count) << 24;
    return 1;
}

static void Make(int texture, uint32_t *picture)
{
    int size = madeSize / 4, t, x, y; /* a tile's pixels */

    for (t = 0; t < TILES; t++) {
        const Tile     *tile = &textures[texture].tiles[t];
        const HdTexHit *hit = &textures[texture].hits[t];
        TilePage        p = PageOf(tile);
        int             w = 0, h = 0;
        const uint8_t  *pixels = hit->image >= 0 ? HdTexImage(hit->image, &w, &h) : NULL;
        uint32_t       *out = picture + ((t >> 2) * madeSize + (t & 3)) * size;

        for (y = 0; y < size; y++) {
            for (x = 0; x < size; x++) {
                int u = p.turned ? Along(tile->u0, tile->u2, p.down, y, size) : Along(tile->u0, tile->u1, p.across, x, size);
                int v = p.turned ? Along(tile->v0, tile->v1, p.across, x, size) : Along(tile->v0, tile->v2, p.down, y, size);
                int width = p.turned ? p.down : p.across, height = p.turned ? p.across : p.down;

                if (!pixels || !Replacement(hit, pixels, w, h, u, v, width, height, size, &out[y * madeSize + x])) {
                    out[y * madeSize + x] = Texel(texture, t, &p, u / size, v / size);
                }
            }
        }
    }
}

/* The texture's pixels for each texel of the game's: the HD textures' (an image has as many as the picture's scale),
   halved where that is more than 8. */
static int Fine(void)
{
    int scale = HdTexActive() ? SDL_max(GpuScale(), 1) : 1;

    return scale > 8 ? scale / 2 : scale;
}

void TrackDetailUpdate(void)
{
    static uint32_t *picture;
    static unsigned  memorySeen;
    static uint64_t  waitedSince;
    int              size = Fine() * 4 * TILE_TEXELS, texture, all, memory, waited, changed = 0;

    all = size != madeSize || HdTexActive() != madeHd || HdTexEpoch() != madeEpoch || !GpuTrackTexturesReady();
    memory = GpuMemoryNumber() != memorySeen;
    waited = SDL_GetTicks() - waitedSince >= 100;
    if (all) {
        if (!GpuMakeTrackTextures(size)) {
            return;
        }
        picture = SDL_realloc(picture, (size_t)size * size * sizeof(*picture));
        madeSize = size;
        madeEpoch = HdTexEpoch();
        madeHd = HdTexActive();
    }
    if (waited) {
        waitedSince = SDL_GetTicks();
    }
    memorySeen = GpuMemoryNumber();
    for (texture = 0; texture < GPU_TRACK_TEXTURES; texture++) {
        int again = all || !textures[texture].made, source, images;

        if (!textures[texture].used || !(again || memory || (waited && textures[texture].waiting))) {
            continue;
        }
        source = SourceChanged(texture);
        images = ReplacementsChanged(texture);
        if (again || source || images) {
            Make(texture, picture);
            GpuSetTrackTexture(texture, picture);
            textures[texture].made = 1;
            changed = 1;
        }
    }
    if (changed) {
        GpuTrackTexturesSet();
    }
}
