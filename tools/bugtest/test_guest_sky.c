/* Wipeout 64's sky is a panorama of its last six pictures; its scenery repeats textures and blends its steam. */
#include "../../platform/original.c"
#include <assert.h>

/* A 4-bit TIM of w x h texels. */
static uint8_t *Tim(int w, int h, int flags, size_t *size)
{
    *size = 64 + (size_t)(w * h / 2);
    uint8_t *tim = SDL_calloc(1, *size);
    PutLe32(tim, 16); PutLe32(tim + 4, 8 | flags);
    PutLe32(tim + 8, 44); PutLe16(tim + 16, 16); PutLe16(tim + 18, 1);
    PutLe32(tim + 52, 12 + w * h / 2); PutLe16(tim + 60, w / 4); PutLe16(tim + 62, h);
    return tim;
}

/* A model of one gouraud quad. */
static void Quad(uint8_t *file, const char *name, int flags, int across, int down)
{
    uint8_t *p = file + 144 + 32;
    memset(file, 0, 220);
    strcpy((char *)file, name);
    PutBe16(file + 16, 4); PutBe16(file + 32, 1);
    PutBe16(p, 8); PutBe16(p + 2, flags);
    p[20] = 31; p[23] = 15; p[24] = 31; p[25] = 15;
    p[26] = (uint8_t)across; p[27] = (uint8_t)down;
}

int main(void)
{
    uint8_t model[144] = {0}, file[220], *p = file + 176;
    TimList sky = {0}, scene = {0};
    N64Material m;
    size_t size;
    int i;

    for (i = 0; i < 18; i++) {
        uint8_t *tim = Tim(56, 36, 0, &size);
        TimAdd(&sky, tim, size);
    }
    uint8_t *made = Wipeout64Sky(model, sizeof(model), &sky, 0, &size);
    assert(made && Be16(made + 16) == 62 && Be16(made + 32) == 72);
    uint8_t *at = made + 144 + 62 * 8;
    int textured = 0;
    for (i = 0; i < 72; i++) {
        int type = Be16(at);
        assert(PrimBytes64(type));
        for (int k = 0; k < (type == 5 ? 3 : 4); k++) assert(Be16(at + 4 + 2 * k) < 62);
        if (type == 8) {
            /* the upper picture of each pair is the second */
            assert(Be16(at + 12) == 12 + textured / 2 % 3 * 2 + !(textured & 1));
            assert(Be16(at + 2) == N64_PRIM && at[18] == 0 && at[19] == 0 && at[24] == 55 && at[25] == 35);
            assert((int16_t)Be16(made + 146 + 8 * Be16(at + 4)) < (int16_t)Be16(made + 146 + 8 * Be16(at + 8)));
            textured++;
        }
        at += PrimBytes64(type);
    }
    assert(textured == 24 && at == made + size);
    SDL_free(made);
    assert(!Wipeout64Sky(model, 100, &sky, 0, &size));
    sky.count = 5;
    assert(!Wipeout64Sky(model, sizeof(model), &sky, 0, &size));
    sky.count = 18;
    TimFree(&sky);

    {
        uint8_t *tim = Tim(32, 16, 0x50, &size), flags[1] = {tim[4]};
        TimAdd(&scene, tim, size);
        PutLe16(tim + 20, 0x8000); PutLe16(tim + 22, 0x8001);
        ClearBlack(&scene);
        assert(Le16(tim + 20) == 0 && (uint16_t)Le16(tim + 22) == 0x8001);
        tim[64] = 7;
        FlipRows(tim, size);
        assert(tim[64] == 0 && tim[64 + 15 * 16] == 7);

        Quad(file, "wall", 0x45, 4, 2);
        Shade64(file, sizeof(file), 3, &scene, flags, NULL);
        assert(Be16(p + 2) == (1 | N64_PRIM | N64_PRIM_MATERIAL));
        assert(PortOriginalMaterial(Be16(p + 26), &m));
        assert(m.w == 32 && m.h == 16 && m.across == 4 && m.down == 2 && !m.blended);
        assert(m.edgeX == N64_MIRROR && m.edgeY == N64_REPEAT);
        assert(N64Wrap(33, 32, m.edgeX) == 30 && N64Wrap(17, 16, m.edgeY) == 1 && N64Wrap(40, 32, N64_CLAMP) == 31);

        Quad(file, "wall", 1, 0, 0);
        Shade64(file, sizeof(file), 3, &scene, flags, NULL);
        assert(Be16(p + 2) == (1 | N64_PRIM));

        Quad(file, "J_STEAM3", 0, 0, 0);
        Shade64(file, sizeof(file), 5, &scene, flags, NULL);
        assert(PortOriginalMaterial(Be16(p + 26), &m) && m.blended);
        assert(m.alpha[0] == 255 && m.alpha[1] == 0 && m.alpha[2] == 255 && m.alpha[3] == 0);

        Quad(file, "flame1", 0, 0, 0);
        Shade64(file, sizeof(file), 4, &scene, flags, NULL);
        assert(PortOriginalMaterial(Be16(p + 26), &m) && m.blended && m.alpha[3] == 0x7F);

        Quad(file, "startfront", 0, 0, 0);
        Shade64(file, sizeof(file), 4, &scene, flags, "body");
        assert(Be16(p + 2) == 0);
        TimFree(&scene);
    }
    {
        uint8_t sections[4 * SECTION_BYTES] = {0}, faces[4 * FACE_BYTES] = {0}, *checkpoints;
        size_t checkpointSize;
        chosen = 0; guests[0].from = FROM_64; guests[0].track = 1; guests[0].startLine = 1;
        mainSections = 4;
        for (i = 0; i < 4; i++) {
            sections[i * SECTION_BYTES + 11] = (i + 1) % 4;
            PutBe16(sections + i * SECTION_BYTES + 142, i);
            PutBe16(sections + i * SECTION_BYTES + 144, 1);
            PutBe16(sections + i * SECTION_BYTES + 152, i);
        }
        faces[FACE_BYTES + 15] = faces[3 * FACE_BYTES + 15] = 0x81;
        assert(Wipeout64Gates(sections, 4, faces, sizeof(faces)));
        assert(gateCount == 2 && gates[0] == 1 && gates[1] == 3);
        checkpoints = MakeCheckpoints(&checkpointSize);
        assert(checkpointSize == 36);
        assert(Le16(checkpoints) == 1 && Le16(checkpoints + 6) == 3);
        assert(Le16(checkpoints + 2) + Le16(checkpoints + 8) == 55);
        assert(Le16(checkpoints + 12) == -1 && Le16(checkpoints + 14) == 0);
        SDL_free(checkpoints);
    }
    puts("guest sky panorama, scenery materials and original checkpoint positions: OK");
    return 0;
}
