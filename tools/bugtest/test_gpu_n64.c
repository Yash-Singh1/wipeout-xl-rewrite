/* Wipeout 64's textures repeat and mirror inside their own rectangle of a page, and its steam blends by opacity. */
#define main HudProbeMain
#include "test_gpu_hud.c"
#undef main

static uint8_t *Draw(const GpuDrawState *state, float span, int alpha)
{
    GpuVertex quad[6] = {{.x=0,.y=0}, {.x=16,.y=0}, {.x=0,.y=4}, {.x=16,.y=0}, {.x=0,.y=4}, {.x=16,.y=4}};
    int w, h;
    GpuFill(0, 0, 16, 4, 0, 0, 0);
    for (int i = 0; i < 6; i++) {
        quad[i].w = 100; quad[i].r = quad[i].g = quad[i].b = 128; quad[i].a = (uint8_t)alpha;
        quad[i].u = quad[i].x / 16 * span; quad[i].v = 1;
    }
    GpuTriangles(state, quad, 6);
    return GpuReadArea(0, 0, 16, 4, &w, &h);
}

int main(void)
{
    assert(SDL_Init(SDL_INIT_VIDEO));
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
    SDL_Window *win = SDL_CreateWindow("N64", 320, 240, SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN);
    SDL_GLContext ctx = SDL_GL_CreateContext(win); assert(ctx);
    portSettings.renderScale = 1; portSettings.consoleDepth = 0; assert(RenderStartBackend(win, RENDER_OPENGL)); assert(GpuInit());
    if (SDL_getenv("WIPEOUT_TEST_METAL")) {
        assert(RenderRequestBackend(RENDER_METAL)); assert(RenderApplyBackend());
    }
    SetScale(1); GpuSetDrawArea(0, 0, 320, 240, 0, 0);
    /* four texels of rising red at (8, 16) of the page at x 512, green all around them */
    for (int i = 0; i < 4; i++) psxVram[400][1 + i] = (uint16_t)(8 * i + 7);
    psxVram[400][5] = 31 << 5;
    for (int y = 0; y < 64; y++) for (int x = 0; x < 16; x++) psxVram[y][512 + x] = y >= 16 && y < 20 && x == 2 ? 0x4321 : 0x5555;
    GpuVramChanged(0, 0, 1024, 512);
    GpuDrawState state = {.textured=1, .semi=-1, .pageX=512, .clutY=400,
                          .windowMaskX=8, .windowMaskY=16, .windowOffsetX=4, .windowOffsetY=4};
    for (int cached = 0; cached < 2; cached++) {
        decodedCacheEnabled = cached;
        for (int edge = N64_CLAMP; edge <= N64_MIRROR; edge++) {
            state.dither = N64_TILE(edge, N64_CLAMP);
            const uint8_t *p = Draw(&state, 16, 255);
            for (int x = 0; x < 16; x++) assert(p[4 * x] == (8 * N64Wrap(x, 4, edge) + 7) * 8 && p[4 * x + 1] == 0);
        }
        state.semi = N64_SEMI; state.dither = N64_TILE(N64_CLAMP, N64_CLAMP);
        const uint8_t *p = Draw(&state, 4, 128);
        assert(abs(p[4 * 15] - 124) <= 2 && p[4 * 15 + 1] == 0);
        assert(p[4 * 4] > 60 && p[4 * 4] < 90); /* filtered between texels */
        state.semi = -1;
    }
    puts("Wipeout 64 textures clamp, repeat and mirror in place and blend by opacity: OK");
    SDL_GL_DestroyContext(ctx); SDL_DestroyWindow(win); SDL_Quit();
}
