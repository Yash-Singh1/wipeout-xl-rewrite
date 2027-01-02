/* Drive the texture upload clock with a tiny compressed sequence, including track-specific cadence. */
#include "../../platform/original.c"
#include <assert.h>
static int picture;
int LoadImage(RECT *rect, u_long *data)
{
    if (rect->h == 2) picture = Le16((uint8_t *)data);
    return 0;
}
int PortSaturnDisc(void) { return 0; }
static uint8_t *Picture(int value)
{
    uint8_t *tim = SDL_calloc(1, 68);
    PutLe32(tim, 16); PutLe32(tim + 4, 8);
    PutLe32(tim + 8, 44); PutLe16(tim + 16, 16); PutLe16(tim + 18, 1);
    PutLe32(tim + 52, 16); PutLe16(tim + 62, 2); PutLe16(tim + 60, 1);
    PutLe16(tim + 64, value);
    return tim;
}
/* A wad of `count` files, the only one in the cartridge. */
static void Wad(int count, const char **names, const void **data, const size_t *sizes)
{
    size_t at = 3 + (size_t)count * 25;
    romSize = at;
    for (int i = 0; i < count; i++) romSize += sizes[i];
    SDL_free(rom);
    rom = SDL_calloc(1, romSize);
    rom[1] = (uint8_t)count;
    for (int i = 0; i < count; i++) {
        strcpy((char *)rom + 3 + i * 25, names[i]);
        PutLe32(rom + 19 + i * 25, (uint32_t)sizes[i]);
        memcpy(rom + at, data[i], sizes[i]);
        at += sizes[i];
    }
}
/* The start line is the first gate after the pit lane. */
static void StartLine(void)
{
    static uint8_t sections[6 * SECTION_BYTES], faces[6 * FACE_BYTES], vertices[16];
    const char *names[] = {"track.trv", "track.trf", "track.trs"};
    const void *data[] = {vertices, faces, sections};
    size_t sizes[] = {sizeof(vertices), sizeof(faces), sizeof(sections)};
    int line, sky;
    for (int i = 0; i < 6; i++) {
        uint8_t *s = sections + i * SECTION_BYTES;
        PutBe32(s, -1); PutBe32(s + 4, (i + 5) % 6); PutBe32(s + 8, (i + 1) % 6);
        PutBe16(s + 142, i); PutBe16(s + 144, 1);
        faces[i * FACE_BYTES + 15] = i == 1 || i == 2 ? 0x41 : i == 4 ? 0x81 : 1;
    }
    Wad(3, names, data, sizes);
    wads[0] = 1;
    assert(Wipeout64Track(0, &line, &sky) && line == 4);
    faces[4 * FACE_BYTES + 15] = 1;
    Wad(3, names, data, sizes);
    assert(Wipeout64Track(0, &line, &sky) && line == 3);
}
/* The start light is its housing and one screen, which shows each stage's pictures. */
static void StartLights(void)
{
    static uint8_t models[6 * 220];
    const char *names[] = {"start.cmp", "start.prm", "slight3.cmp", "slight2.cmp", "slight1.cmp", "slightGO.cmp"};
    const void *data[6];
    size_t sizes[6];
    Layout layout = {0};
    TimList textures = {0};
    for (int i = 0; i < 6; i++) {
        uint8_t *m = models + i * 220;
        strcpy((char *)m, i == 3 ? "body" : "front");
        PutBe16(m + 16, 4); PutBe16(m + 32, 1);
        if (i != 3) PutBe32(m + 92, -750);
        PutBe16(m + 176, 8); PutBe16(m + 178, 1); PutBe16(m + 182, 1);
        if (i == 1) { data[i] = models; sizes[i] = sizeof(models); continue; }
        TimList frames = {0};
        for (int k = 0; k < 2; k++) TimAdd(&frames, Picture(i * 10 + k), 68);
        data[i] = Pack(&frames, &sizes[i]);
        TimFree(&frames);
    }
    Wad(6, names, data, sizes);
    effects = raceModels = 1;
    chosen = builtFor = 0; guests[0].from = FROM_64; guests[0].track = 5;
    assert(PortOriginal64Index() == 5);
    TimAdd(&textures, Picture(0), 68);
    size_t size;
    uint8_t *light = MakeLights64(&layout, &textures, &size);
    assert(light && size == 144 + 64 + 88 && textures.count == 3);
    uint8_t *screen = light + 208, *body = screen + 44;
    assert(Be16(light + 16) == 8 && Be16(light + 32) == 2);
    assert((int16_t)Be16(light + 148) == -750 && Be16(light + 180) == 0);
    assert(Be16(screen + 12) == 1 && screen[28] == 192 && Be16(screen + 2) == (1 | N64_PRIM));
    assert(Be16(body + 6) == 5 && Be16(body + 12) == 1);
    PortOriginalLight(0, 0); assert(picture == 20);
    PortOriginalLight(1, 3); assert(picture == 31);
    PortOriginalLight(3, 0); assert(picture == 50);
    FreeAnimations();
    PortOriginalLight(0, 0); assert(picture == 50);
    for (int i = 0; i < 6; i++) if (i != 1) SDL_free((void *)data[i]);
    SDL_free(light); TimFree(&textures); LayoutFree(&layout);
    raceModels = 0;
}
static void Sequence(const char *name, int trackIndex)
{
    TimList frames = {0}, scene = {0};
    uint8_t *cmp;
    size_t size;
    int own = 0;
    for (int k = 0; k < 4; k++) {
        uint8_t *tim = SDL_calloc(1, 68);
        PutLe32(tim, 16); PutLe32(tim + 4, 8);
        PutLe32(tim + 8, 44); PutLe16(tim + 16, 16); PutLe16(tim + 18, 1);
        PutLe32(tim + 52, 16); PutLe16(tim + 62, 2); PutLe16(tim + 60, 1);
        PutLe16(tim + 64, k);
        TimAdd(&frames, tim, 68);
    }
    {
        uint8_t *first = SDL_malloc(68);
        memcpy(first, frames.tims[0], 68);
        TimAdd(&scene, first, 68);
    }
    cmp = Pack(&frames, &size);
    romSize = 28 + size;
    rom = SDL_calloc(1, romSize);
    effects = 1; rom[1] = 1;
    memcpy(rom + 3, name, strlen(name)); PutLe32(rom + 19, (uint32_t)size);
    memcpy(rom + 28, cmp, size);
    chosen = builtFor = 0; guests[0].from = FROM_64; guests[0].track = trackIndex;
    FindAnimations(&scene, &own);
    assert(own == 1 && animationCount == 1);
    picture = -1; PortOriginalAnimate(0); assert(picture == 0);
    if (!strcmp(name, "flame.cmp")) {
        PortOriginalAnimate(1); PortOriginalAnimate(2); assert(picture == 0);
        PortOriginalAnimate(3); assert(picture == 1);
        PortOriginalAnimate(6); assert(picture == 2);
    } else if (trackIndex == 2) {
        PortOriginalAnimate(1); assert(picture == 1);
        PortOriginalAnimate(2); assert(picture == 2);
    } else {
        PortOriginalAnimate(1); assert(picture == 0);
        PortOriginalAnimate(2); assert(picture == 1);
    }
    FreeAnimations(); TimFree(&frames); TimFree(&scene); SDL_free(cmp); SDL_free(rom); rom = NULL;
}
int main(void)
{
    Sequence("flame.cmp", 4);
    Sequence("steam.cmp", 2);
    Sequence("steam.cmp", 5);
    StartLine();
    StartLights();
    puts("Machaon flames and Sokana/Terafumos steam upload at their original cadence; start line and lights: OK");
    return 0;
}
