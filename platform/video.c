/* The SDL window, graphics device and event pump. */
#include <SDL3/SDL.h>
#include "render/state.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "debug_ui.h"
#include "flight.h"
#include "link.h"
#include "platform.h"
#include "psx/gpu.h"
#include "psx/psx_io.h"
#include "settings.h"
#include "updates.h"
#include "touch.h"
#include "trace.h"
#ifdef PORT_SECOND_GAME
#include "second/second.h"
#endif

static SDL_Window *window;
static SDL_GLContext context;

PortFlight portFlight;
static bool looking;
static float lookTravel;
static bool panning;
static float panX, panY;

void PortFlightRelease(void)
{
    PortFlight *f = &portFlight;
    f->forward = f->back = f->left = f->right = f->rise = f->fall = f->fast = 0;
    f->panLeft = f->panRight = f->panUp = f->panDown = 0;
    f->mouseX = f->mouseY = f->dragX = f->dragY = 0;
    f->run.scrubbing = 0;
    panning = false;
    if (looking) SDL_SetWindowRelativeMouseMode(window, false);
    looking = false;
}

void PortFlightStep(int direction, int key)
{
    FlightStudio *s = &portFlight.studio;
    int i;
    double frame = direction > 0 ? SDL_floor(s->frame)+1 : SDL_ceil(s->frame)-1;
    if (key) {
        frame = direction > 0 ? s->length : 0;
        for (i = 0; i < s->count; i++) {
            int at = s->keys[i];
            if (direction > 0 ? at > s->frame && at < frame : at < s->frame && at > frame) frame = at;
        }
    }
    s->playing = 0;
    s->frame = SDL_clamp(frame, 0, s->length);
}

void PortFlightToggleRun(void)
{
    FlightRun *r = &portFlight.run;
    if (!r->count) return;
    r->active = !r->active;
    r->restart = r->active;
    if (r->active) {
        r->lap = 1; r->distance = 0;
        /* Asked to run, it runs: also from a frozen scene, and whatever the free camera was still doing. */
        portFlight.frozen = portFlight.focus = 0;
        portFlight.seek = FLIGHT_FREE;
        PortFlightRelease();
    }
    r->scrubbing = 0;
}

void PortFlightToggle(void)
{
    FlightStudio *s = &portFlight.studio;
    if (s->length <= 0) return;
    if (!s->playing && s->frame >= s->length) s->frame = 0;
    s->playing = !s->playing;
}

void PortFlightResetView(void)
{
    FlightStudio *s = &portFlight.studio;
    s->offset[0] = s->offset[1] = s->offset[2] = 0;
    s->yaw = s->sky ? portFlight.yaw : 2.17f;
    s->pitch = s->sky ? portFlight.pitch : .24f;
    s->zoom = 1;
    if (s->faceOn) {
        s->yaw = s->frontYaw;
        s->pitch = s->frontPitch;
    } else if (s->radius > 1 && s->length > 0) {
        /* Start broadside to the longest horizontal displacement. A
           head-on projection can hide most of a translating clip. */
        double longest = 0;
        for (int i = 1; i < FLIGHT_SAMPLES; i++) {
            double dx = s->samples[i].position[0] - s->samples[0].position[0];
            double dz = s->samples[i].position[2] - s->samples[0].position[2];
            if (dx*dx + dz*dz > longest) {
                longest = dx*dx + dz*dz;
                s->yaw = (float)SDL_atan2(-dz, dx);
            }
        }
    }
}

/* Releases still go to the pad, including any held when the camera detached. */
static int FlightEvent(const SDL_Event *event)
{
    PortFlight *f = &portFlight;
    int down = event->type == SDL_EVENT_KEY_DOWN;
    if (event->type == SDL_EVENT_WINDOW_FOCUS_LOST || DebugUiOpen()) {
        if (f->active) PortFlightRelease();
        return 0;
    }
    if (down && event->key.scancode == SDL_SCANCODE_F6 && (f->menu || f->available || f->active)) {
        if (!event->key.repeat) {
            if (f->menu) f->nextRace = !f->nextRace;
            else f->request = !f->request;
        }
        return 1;
    }
    if (!f->active) return 0;
    if (down && !SDL_TextInputActive(window) && (event->key.scancode == SDL_SCANCODE_P ||
        (f->pixels && event->key.scancode == SDL_SCANCODE_ESCAPE))) {
        if (!event->key.repeat) {
            f->pixels = !f->pixels;
            f->pinX = -1;
        }
        return 1;
    }
    /* Let Escape dismiss a viewport menu before it can exit the viewer. */
    if (down && event->key.scancode == SDL_SCANCODE_ESCAPE && !f->hidden && DebugUiEvent(event)) return 1;
    FlightStudio *s = &f->studio;
    /* The two cameras share movement keys, never coordinates. Release
       keys even if a numeric editor acquired focus while flying. */
    if (event->type == SDL_EVENT_KEY_UP || (down && !SDL_TextInputActive(window))) {
        switch (event->key.scancode) {
        case SDL_SCANCODE_W: f->forward = down; return down;
        case SDL_SCANCODE_S: f->back = down; return down;
        case SDL_SCANCODE_A: f->left = down; return down;
        case SDL_SCANCODE_D: f->right = down; return down;
        case SDL_SCANCODE_Q: f->fall = down; return down;
        case SDL_SCANCODE_E: f->rise = down; return down;
        case SDL_SCANCODE_LSHIFT: case SDL_SCANCODE_RSHIFT: f->fast = down; return down;
        default: break;
        }
    }
    if (s->model) {
        panning = false;
        /* Let the timeline's numeric editor receive modifiers and Enter. */
        if (!down || SDL_TextInputActive(window) || event->key.scancode == SDL_SCANCODE_LCTRL ||
            event->key.scancode == SDL_SCANCODE_RCTRL) return 0;
        switch (event->key.scancode) {
        case SDL_SCANCODE_LEFT: case SDL_SCANCODE_RIGHT:
            PortFlightStep(event->key.scancode == SDL_SCANCODE_LEFT ? -1 : 1, event->key.mod & SDL_KMOD_SHIFT);
            break;
        case SDL_SCANCODE_SPACE: if (!event->key.repeat) PortFlightToggle(); break;
        case SDL_SCANCODE_HOME: s->frame = 0; s->playing = 0; break;
        case SDL_SCANCODE_END: s->frame = s->length; s->playing = 0; break;
        case SDL_SCANCODE_F: PortFlightResetView(); break;
        case SDL_SCANCODE_H: if (!event->key.repeat) f->hidden = !f->hidden; break;
        case SDL_SCANCODE_ESCAPE: case SDL_SCANCODE_O:
            if (!event->key.repeat) { s->request = NULL; f->hidden = 0; }
            break;
        case SDL_SCANCODE_RETURN: if (!event->key.repeat) f->request = 0; break;
        case SDL_SCANCODE_GRAVE: case SDL_SCANCODE_TAB: return 0;
        default: break;
        }
        return 1;
    }
    if (down && !event->key.repeat && event->key.scancode == SDL_SCANCODE_O) {
        if (f->selected.hit.model) s->request = f->selected.hit.model;
        else if (f->clipCount) s->request = f->clips[0].model;
        f->hidden = 0;
        return 1;
    }
    if (event->type == SDL_EVENT_MOUSE_BUTTON_DOWN || event->type == SDL_EVENT_MOUSE_BUTTON_UP) {
        if (event->button.button == SDL_BUTTON_RIGHT) {
            /* Relative mode locks the cursor, so ImGui's drag distance
               alone can't distinguish looking around from a click. */
            if (event->type == SDL_EVENT_MOUSE_BUTTON_DOWN) {
                looking = true;
                lookTravel = 0;
            } else {
                if (looking && lookTravel < 3) f->pinX = -1;
                looking = false;
            }
            SDL_SetWindowRelativeMouseMode(window, looking);
        } else if (event->button.button == SDL_BUTTON_MIDDLE) {
            int w, h;
            panning = event->type == SDL_EVENT_MOUSE_BUTTON_DOWN && (f->hidden || !f->overTools) &&
                      f->width > 0 && f->height > 0 && SDL_GetWindowSize(window, &w, &h) && w > 0 && h > 0;
            if (panning) {
                panX = event->button.x;
                panY = event->button.y;
                f->pickX = 160 + (panX / w - f->pictureX - f->width * .5f) * f->columns / f->width;
                f->pickY = (panY / h - f->pictureY) * f->lines / f->height;
                f->pick = FLIGHT_PROBE;
            }
        }
    } else if (event->type == SDL_EVENT_MOUSE_MOTION && panning && !looking) {
        int w, h;
        if (SDL_GetWindowSize(window, &w, &h) && w > 0 && h > 0) {
            f->dragX += (event->motion.x - panX) * f->columns / (w * f->width);
            f->dragY += (event->motion.y - panY) * f->lines / (h * f->height);
        }
        panX = event->motion.x;
        panY = event->motion.y;
    } else if (event->type == SDL_EVENT_MOUSE_MOTION && looking) {
        lookTravel += SDL_fabsf(event->motion.xrel) + SDL_fabsf(event->motion.yrel);
        f->mouseX += event->motion.xrel;
        f->mouseY += event->motion.yrel;
    } else if (event->type == SDL_EVENT_MOUSE_WHEEL) {
        f->zoom = SDL_clamp(f->zoom * SDL_powf(1.13f, event->wheel.y), .5f, 5.f);
    }
    if (!down && event->type != SDL_EVENT_KEY_UP) return 0;
    switch (event->key.scancode) {
    case SDL_SCANCODE_LEFT: f->panLeft = down; break;
    case SDL_SCANCODE_RIGHT: f->panRight = down; break;
    case SDL_SCANCODE_UP: f->panUp = down; break;
    case SDL_SCANCODE_DOWN: f->panDown = down; break;
    case SDL_SCANCODE_R: if (down && !event->key.repeat) PortFlightToggleRun(); break;
    case SDL_SCANCODE_SPACE: if (down && !event->key.repeat) f->frozen = !f->frozen; break;
    case SDL_SCANCODE_I: if (down && !event->key.repeat) f->inspector = !f->inspector; break;
    case SDL_SCANCODE_F:
        if (down && f->run.active) f->run.yaw = f->run.pitch = 0;
        else if (down) f->seek = f->section;
        break;
    case SDL_SCANCODE_H: if (down && !event->key.repeat) { f->hidden = !f->hidden; f->run.scrubbing = 0; } break;
    case SDL_SCANCODE_HOME: if (down) f->seek = FLIGHT_HOME; break;
    case SDL_SCANCODE_ESCAPE:
        if (f->run.active) { if (down && !event->key.repeat) PortFlightToggleRun(); break; }
        /* fall through */
    case SDL_SCANCODE_RETURN:
        if (down && !event->key.repeat) f->request = 0;
        break;
    case SDL_SCANCODE_GRAVE: case SDL_SCANCODE_TAB: return 0;
    default: break;
    }
    return down;
}

#ifdef __EMSCRIPTEN__
#include <emscripten.h>
/* One visible presentation per browser refresh. Resume after its compositor
   turn, so another picture cannot overwrite it or accumulate extra GPU work.
   Field catch-up in libetc keeps simulation time separate from presentation. */
EM_ASYNC_JS(void, ShowPicture, (void), {
    Module.pictureUnseen = true;
    if (!document.hidden) await new Promise(requestAnimationFrame);
    await Module.gamePresentation.wait();
    await new Promise(function (resolve) { setTimeout(resolve, document.hidden ? 16 : 0); });
    Module.pictureUnseen = false;
});
#endif

/* Input events go to the pad emulation (platform/psx), which defines this. */

void PortLog(const char *format, ...)
{
    static int enabled = -1;
    va_list arguments;

    if (enabled < 0) {
        enabled = SDL_getenv("WIPEOUT_DEBUG") != NULL;
    }
    if (enabled) {
        va_start(arguments, format);
        vfprintf(stderr, format, arguments);
        va_end(arguments);
    }
}

int PortVideoInit(void)
{
    SDL_WindowFlags flags = SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY;

#ifdef PORT_SECOND_GAME
    if (portConfig.secondPlayer) {
        /* the second player's game: it draws with the hidden window the first game made for it (windows are the
           main thread's), on its own thread */
        window = PortSecondGameWindow();
        context = PortSecondGameContext();
        if (!window || !context || !SDL_GL_MakeCurrent(window, context)) {
            SDL_Log("second player: %s", SDL_GetError());
            return 0;
        }
        /* This offscreen producer uses the host's OpenGL context on its worker thread. */
        if (!RenderStartBackend(window, RENDER_OPENGL)) {
            SDL_Log("second player renderer: %s", RenderBackendError());
            return 0;
        }
        PortSwapInterval(0);
        return GpuInit();
    }
#endif
    /* Visible benchmarks still use test isolation for settings and saves. */
    if (portConfig.hidden && !SDL_getenv("WIPEOUT_SHOW_TEST_WINDOW")) {
        flags |= SDL_WINDOW_HIDDEN;
    } else if (portConfig.fullscreen) {
        flags |= SDL_WINDOW_FULLSCREEN;
    }
#if defined(__EMSCRIPTEN__) || defined(PORT_MOBILE)
#ifdef __EMSCRIPTEN__
    /* viewport.js owns CSS bounds; SDL's resizable window follows them at the current pixel density. */
    /* The game owns its offscreen depth and alpha buffers. The browser's
       presentation surface is opaque and needs neither attachment. */
    SDL_GL_SetAttribute(SDL_GL_ALPHA_SIZE, 0);
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 0);
    SDL_GL_SetAttribute(SDL_GL_STENCIL_SIZE, 0);
#else
    flags |= SDL_WINDOW_FULLSCREEN; /* a phone or tablet: the whole screen */
#endif
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3); /* WebGL 2, OpenGL ES 3 */
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_ES);
#else
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_FLAGS, SDL_GL_CONTEXT_FORWARD_COMPATIBLE_FLAG);
#endif
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
#ifdef PORT_MOBILE
    SDL_SetHint(SDL_HINT_ORIENTATIONS, "LandscapeLeft LandscapeRight"); /* (the game is wide, whichever way up) */
#endif
    window = SDL_CreateWindow("Wipeout XL", portConfig.windowWidth, portConfig.windowHeight, flags);
    if (!window) {
        SDL_Log("window: %s", SDL_GetError());
        return 0;
    }
#if defined(SDL_PLATFORM_LINUX) && SDL_VERSION_ATLEAST(3, 4, 0)
    {
        /* the icon installed with the program (or in its AppImage): the desktop finds it by the menu entry, and an
           AppImage has none */
        char path[1024];
        SDL_Surface *icon;

        SDL_snprintf(path, sizeof(path), "%s../share/icons/hicolor/128x128/apps/wipeoutxl.png",
                     SDL_GetBasePath() ? SDL_GetBasePath() : "");
        if ((icon = SDL_LoadPNG(path)) != NULL) {
            SDL_SetWindowIcon(window, icon);
            SDL_DestroySurface(icon);
        }
    }
#endif
    context = SDL_GL_CreateContext(window);
    if (!context) {
        SDL_Log("OpenGL: %s", SDL_GetError());
        return 0;
    }
    SDL_GL_MakeCurrent(window, context);
    SDL_SetPointerProperty(SDL_GetWindowProperties(window), "wipeout.opengl.context", context);
    RenderBackend preferred = (RenderBackend)portSettings.graphicsBackend;
    const char *renderer = SDL_getenv("WIPEOUT_RENDERER");
    if (renderer && !RenderFindBackend(renderer, &preferred))
        preferred = RenderDefaultBackend();
    if (!RenderBackendAvailable(preferred))
        preferred = RenderDefaultBackend();
    int useDefault = preferred == RenderDefaultBackend();
    int ready = useDefault ? RenderStart(window) : RenderStartBackend(window, preferred);
    if (!ready) {
        SDL_Log("renderer: %s", RenderBackendError());
        if (useDefault || !RenderStart(window))
            return 0;
    }
    portSettings.graphicsBackend = RenderActiveBackend();
#ifdef SDL_PLATFORM_IOS
    GpuSetWindowFramebuffer((unsigned int)SDL_GetNumberProperty(SDL_GetWindowProperties(window),
                                                                SDL_PROP_WINDOW_UIKIT_OPENGL_FRAMEBUFFER_NUMBER, 0));
#endif
    TouchInit(window);
    if (!portConfig.hidden || SDL_getenv("WIPEOUT_DEBUG_UI")) {
        DebugUiInit(window, context); /* WIPEOUT_DEBUG_UI: also in a hidden test run */
    }
    PortSwapInterval(1);
    return GpuInit();
}

SDL_Window *PortWindow(void)
{
    return window;
}

/* The game paces itself to the console's field rate (libetc.c). On screen each picture also waits for the
   display's refresh, so it never tears (adaptive where the driver offers it), unless the frame rate is
   uncapped or capped (the settings); tests run unthrottled. */
void PortSwapInterval(int vsync)
{
    if (portConfig.hidden || portConfig.fixedStep)
        vsync = 0;
    RenderSetVsync(vsync);
}

double PortDisplayRefresh(void)
{
    static uint64_t asked;
    static double rate;
    uint64_t now = SDL_GetTicks();

    if (!asked || now - asked > 1000) { /* (the window can move to another display) */
        const SDL_DisplayMode *mode = window ? SDL_GetCurrentDisplayMode(SDL_GetDisplayForWindow(window)) : NULL;

        rate = mode ? mode->refresh_rate : 0.0;
        asked = now;
    }
    return rate;
}

void PortVideoShutdown(void)
{
    DebugUiShutdown();
    RenderStop();
#ifdef PORT_SECOND_GAME
    if (portConfig.secondPlayer) {
        return; /* (its window and drawing context are the first game's to close: host.c) */
    }
#endif
    if (context) {
        SDL_GL_DestroyContext(context);
    }
    if (window) {
        SDL_DestroyWindow(window);
    }
}

int PortWindowFullscreen(void)
{
    return window && (SDL_GetWindowFlags(window) & SDL_WINDOW_FULLSCREEN) != 0;
}

void PortWindowSize(int *width, int *height)
{
    SDL_GetWindowSize(window, width, height);
}

void PortDrawableSize(int *width, int *height)
{
    SDL_GetWindowSizeInPixels(window, width, height);
}

static int shown;

int PortShownFrames(void)
{
    return shown;
}

static void Capture(void)
{
    int width, height;
    unsigned char *pixels;
    char path[1024];
    FILE *file;
    int y;

    shown++;
    if (!portConfig.captureDir || portConfig.captureEvery <= 0 || shown < portConfig.captureFrom ||
        (portConfig.captureTo && shown > portConfig.captureTo) ||
        shown % portConfig.captureEvery) {
        return;
    }
    PortDrawableSize(&width, &height);
    /* The device contract returns window pixels in RGBA order. */
    pixels = SDL_malloc((size_t)width * height * 4);
    RgReadPixels(0, 0, width, height, RG_RGBA, RG_UNSIGNED_BYTE, pixels);
    if (SDL_getenv("WIPEOUT_ALPHA_CHECK")) {
        /* tests: pixels the window would show see-through */
        long low = 0, k;

        for (k = 0; k < (long)width * height; k++) {
            low += pixels[k * 4 + 3] < 255;
        }
        PortLog("alpha: frame %d has %ld see-through pixels\n", shown, low);
    }
    SDL_snprintf(path, sizeof(path), "%s/frame_%06d.ppm", portConfig.captureDir, shown);
    file = fopen(path, "wb");
    if (file) {
        fprintf(file, "P6\n%d %d\n255\n", width, height);
        size_t k;

        for (k = 0; k < (size_t)width * height; k++) { /* RGBA to RGB, in place */
            memmove(pixels + k * 3, pixels + k * 4, 3);
        }
        for (y = height - 1; y >= 0; y--) {
            fwrite(pixels + (size_t)y * width * 3, 1, (size_t)width * 3, file);
        }
        fclose(file);
    }
    SDL_free(pixels);
}

/* Tests (WIPEOUT_VRAM_DUMP=file.ppm): all of video memory as a picture. */
void PortDumpVram(void)
{
    const char *path = SDL_getenv("WIPEOUT_VRAM_DUMP");
    FILE *file;
    int x, y;

    if (!path || !(file = fopen(path, "wb"))) {
        return;
    }
    GpuReadBack(0, 0, 320, VRAM_HEIGHT); /* the drawn part; the rest is only ever uploaded */
    fprintf(file, "P6\n%d %d\n255\n", VRAM_WIDTH, VRAM_HEIGHT);
    for (y = 0; y < VRAM_HEIGHT; y++) {
        for (x = 0; x < VRAM_WIDTH; x++) {
            uint16_t v = psxVram[y][x];

            fputc((v & 31) * 255 / 31, file);
            fputc((v >> 5 & 31) * 255 / 31, file);
            fputc((v >> 10 & 31) * 255 / 31, file);
        }
    }
    fclose(file);
}

/* For real-time intervals in hidden runs, set WIPEOUT_INTERPOLATE=1 and leave WIPEOUT_FIXED_STEP
   and WIPEOUT_FRAMECAP unset. Even WIPEOUT_FRAMECAP=0 turns recording on. */
static void TimingLog(void)
{
    static int opened, wasRacing;
    static FILE *file, *intervals;
    static uint64_t previous;
    static uint64_t last, frames, fieldCount;
    static int pictures;
    uint64_t now;
    int racing;

    if (!opened) {
        const char *path = SDL_getenv("WIPEOUT_TIMING_LOG");
        const char *intervalPath = SDL_getenv("WIPEOUT_FRAME_TIMING_LOG");
        if (intervalPath && !portConfig.secondPlayer) intervals = fopen(intervalPath, "w");
        if (intervals) fprintf(intervals, "seconds,interval_ms,game_frame\n");
        opened = 1;
        if (path && !portConfig.secondPlayer) file = fopen(path, "w");
        if (file) fprintf(file, "seconds,display_fps,game_fps,field_hz,racing,cap\n");
    }
    if (!file && !intervals) return;
    now = SDL_GetTicksNS();
    if (intervals && previous)
        fprintf(intervals, "%.6f,%.6f,%llu\n", now / 1e9, (now - previous) / 1e6,
                (unsigned long long)PortGameFrames());
    previous = now;
    if (!file) return;
    racing = PortLinkRaceActive() && PortLinkSplit();
    if (!last || racing != wasRacing) {
        last = now; frames = PortGameFrames(); fieldCount = PsxFieldCount(); pictures = shown;
        wasRacing = racing;
    } else if (now - last >= 1000000000ull) {
        double seconds = (now - last) / 1e9;
        fprintf(file, "%.3f,%.3f,%.3f,%.3f,%d,%d\n", now/1e9, (shown-pictures)/seconds,
                (PortGameFrames()-frames)/seconds, (PsxFieldCount()-fieldCount)/seconds, racing,
                portSettings.frameRate == FRAME_RATE_CAPPED ? portSettings.frameCap : 0);
        fflush(file);
        last = now; frames = PortGameFrames(); fieldCount = PsxFieldCount(); pictures = shown;
    }
}

/* Deterministic integration runs can exercise repeated switches while a race
   is running. Visible games use the console selector. */
static void TestBackendSwitch(void)
{
    static const char *next;
    static int checked;
    if (!portConfig.hidden)
        return;
    if (!checked) {
        next = SDL_getenv("WIPEOUT_RENDERER_SWITCH");
        checked = 1;
    }
    if (!next || !*next)
        return;
    unsigned frame;
    char name[24];
    int used = 0;
    if (SDL_sscanf(next, "%u:%23[^,]%n", &frame, name, &used) < 2 || !used) {
        next = NULL;
        return;
    }
    if (shown < (int)frame)
        return;
    RenderRequestBackendName(name);
    next += used;
    if (*next == ',')
        next++;
}

void PortVideoPresent(void)
{
    /* The picture is opaque: blending (the subtractive modes, the fade) also changes the alpha the
       framebuffer holds, and the window system composites the window with it, so such pixels showed
       what is behind the window (black holes where ship shadows were). */
    RgDisable(RG_SCISSOR_TEST); /* the presenters leave the window's framebuffer bound */
    DebugUiRender();
    RgDisable(RG_SCISSOR_TEST);
    RgColorMask(0, 0, 0, 1);
    RgClearColor(0,0,0,1);
    RgClear(RG_COLOR_BUFFER_BIT);
    RgColorMask(1, 1, 1, 1);
    Capture();
    RenderPresent();
    TestBackendSwitch();
    RenderBackend oldBackend = RenderActiveBackend();
    RenderApplyBackend();
    if (oldBackend != RenderActiveBackend()) {
        portSettings.graphicsBackend = RenderActiveBackend();
        PortSettingsSave();
    }
    PsxEndPresentation();
    TimingLog();
#ifdef __EMSCRIPTEN__
    ShowPicture();
#endif
}

/* Native swap pacing belongs to the device. Web pacing is completed by
   ShowPicture for both game and interpolated pictures. */
void PortVideoBetweenFrames(void)
{
}

/* The hidden test window never has the focus: it counts as focused unless its script says otherwise. */
static int scriptedFocus = 1;

int PortWindowFocused(void)
{
    if (portConfig.hidden) {
        return scriptedFocus;
    }
    return window && (SDL_GetWindowFlags(window) & SDL_WINDOW_INPUT_FOCUS);
}

int PortFocusPause(void)
{
    return !portSettings.noFocusPause && !PortWindowFocused();
}

int PortSurround(void)
{
    return portSettings.surround != SURROUND_OFF || PortTracing();
}

void PortAutoSaveAtExit(void); /* (game/src/portsave.c) */

void PortQuit(void)
{
    SDL_Event event;

    if (portConfig.secondPlayer) {
        exit(0); /* the second player's game ends alone (its thread: platform/second/) */
    }
    SDL_zero(event);
    event.type = SDL_EVENT_QUIT;
    SDL_PushEvent(&event); /* (the next PortPumpEvents closes the game) */
}

int PortPumpEvents(void)
{
    SDL_Event event;

    PortInputScript(PsxFieldCount());
    if (PortLinkRole() == LINK_SLAVE) {
        /* the second player's game: the window and its events are the first's */
        return !PortLinkQuitRequested();
    }
    PortUpdatesPoll();
    {
        static int headphones = -1;
        int now = portSettings.surround == SURROUND_HEADPHONES && !PortTracing();

        if (now != headphones) {
            headphones = now;
            PsxAudioSetSurround(now); /* (the setting can change in the debug console) */
        }
    }
    while (SDL_PollEvent(&event)) {
        if (event.type == SDL_EVENT_QUIT) {
            PortAutoSaveAtExit(); /* what changed since the last save (game/src/portsave.c) */
            return 0;
        }
        /* Alt+Enter and F11 switch between window and full screen */
        if (event.type == SDL_EVENT_KEY_DOWN && !event.key.repeat &&
            (event.key.scancode == SDL_SCANCODE_F11 ||
             (event.key.scancode == SDL_SCANCODE_RETURN && (event.key.mod & SDL_KMOD_ALT)))) {
            SDL_SetWindowFullscreen(window, !(SDL_GetWindowFlags(window) & SDL_WINDOW_FULLSCREEN));
            continue;
        }
#if !defined(__EMSCRIPTEN__) && !defined(PORT_MOBILE)
        /* the next start is full screen or not as the window is now (F11, Alt+Enter or the title bar's button) */
        if ((event.type == SDL_EVENT_WINDOW_ENTER_FULLSCREEN || event.type == SDL_EVENT_WINDOW_LEAVE_FULLSCREEN) &&
            portSettings.fullscreen != (event.type == SDL_EVENT_WINDOW_ENTER_FULLSCREEN)) {
            portSettings.fullscreen = event.type == SDL_EVENT_WINDOW_ENTER_FULLSCREEN;
            PortSettingsSave();
        }
#endif
        if (FlightEvent(&event) || DebugUiEvent(&event)) {
            continue; /* the debug console's (the ~ key) */
        }
        if (TouchEvent(&event)) {
            continue; /* the touch controls' */
        }
        if (portConfig.hidden && (event.type == SDL_EVENT_WINDOW_FOCUS_LOST || event.type == SDL_EVENT_WINDOW_FOCUS_GAINED)) {
            scriptedFocus = event.type == SDL_EVENT_WINDOW_FOCUS_GAINED;
        }
        PsxInputEvent(&event);
    }
    TouchUpdate();
    return 1;
}
