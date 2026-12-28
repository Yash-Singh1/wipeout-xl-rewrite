/* Shared between the platform modules (not included by game code). */
#ifndef PORT_PLATFORM_H
#define PORT_PLATFORM_H

#include <SDL3/SDL_platform_defines.h>
#include <stdint.h>

/* Phones and tablets (iOS, Android): one window filling the screen, touch controls, no second player's game (platform/second/). */
#if defined(SDL_PLATFORM_IOS) || defined(SDL_PLATFORM_ANDROID)
#define PORT_MOBILE 1
#endif

typedef struct PortConfig {
    const char *discPath;    /* the PS1 disc image's .cue */
    const char *discGiven;   /* the disc as given: the .cue, a .bin, an archive (discimage.c) */
    const char *savePath;    /* writable: memory card files */
    int windowWidth, windowHeight, fullscreen;
    int muted;               /* tests: no audio device */
    int hidden;              /* tests: no visible window */
    int fixedStep;           /* tests: no real-time pacing; time advances only with the game */
    int frameLimit;          /* tests: stop after this many video fields (0 = no limit) */
    const char *captureDir;  /* tests: save shown frames as PPM */
    int captureEvery;
    int captureFrom;         /* the first shown frame saved */
    int captureTo;           /* ... and the last (0: no end) */
    const char *executable;  /* argv[0]: the game restarts with another disc from it (PortRestart) */
    int secondPlayer;        /* the second player's game (link.c, platform/second/) */
} PortConfig;
extern PortConfig portConfig;

/* video.c: the window and its OpenGL, 3.3 core on the desktop and OpenGL ES 3 on the web (WebGL 2), iOS and
   Android; every shader begins with this line */
#if defined(__EMSCRIPTEN__) || defined(PORT_MOBILE)
#define PORT_GLSL_VERSION "#version 300 es\n"
#else
#define PORT_GLSL_VERSION "#version 330 core\n"
#endif
int PortVideoInit(void);
struct SDL_Window *PortWindow(void); /* the game's window (for dialogs over it) */
void PortVideoShutdown(void);
void PortVideoPresent(void);
void PortVideoBetweenFrames(void); /* before a picture between the game's frames (the web paces them) */
void PortSwapInterval(int vsync); /* whether pictures wait for the display's refresh */
void PortDumpVram(void);
void PortDrawableSize(int *width, int *height); /* in pixels */
void PortWindowSize(int *width, int *height);   /* in the window system's points (--window) */
int PortWindowFullscreen(void);
/* main.c: the game starts again with this disc image (the debug console); returns only on failure. */
int PortRestart(const char *discPath);
/* Whether the window has the input focus (always, for the hidden test window). */
int PortWindowFocused(void);
int PortAnalogSteeringEnabled(void); /* ordinary gamepad sticks steer proportionally in races */
/* Pumps window and input events; returns 0 when the user closed the window. */
int PortPumpEvents(void);

/* libetc.c: one video field passes (VSync, and waits inside the libraries such
   as CD reads): the clock advances, the game's vblank callback runs, the
   display is shown and events are pumped. */
void PsxVBlank(void);
/* The fields that have passed by the wall clock, without waiting: while the second player's game waits
   for the first's over the link (link.c), as the console's vertical blanks go on during a transfer. */
void PsxPassFields(void);
/* One presentation budget for field scanout and interpolation. Beginning is nonblocking; ending follows swap. */
uint64_t PsxNextPresentation(void);
int PsxBeginPresentation(void);
void PsxEndPresentation(void);
void PsxDropPresentation(void); /* begun, but nothing is shown after all */
uint64_t PsxFrameStart(void);  /* the moment the frame being drawn belongs to, in SDL_GetTicksNS's time */
uint64_t PsxPictureTime(void); /* the moment the picture being drawn is for */
double PortDisplayRefresh(void); /* the window's display's refreshes a second (0: not known) */
uint64_t PsxFieldCount(void);
uint64_t PsxScanlines(void);  /* since power-on */

/* libgpu.c */
void PsxShowDisplay(void);
/* Frame interpolation (libgpu.c): whether the display draws pictures between the game's frames (the settings, not
   in tests or a linked game); whether there is a frame to move towards now; one such picture, drawn and shown. */
int PsxInterpolationOn(void);
int PsxCanInterpolate(void);
void PsxDrawInterpolated(void);
void PsxDrawInterpolatedAt(float along); /* 0: the frame before .. 1: the frame to come */
int PsxInterpolationTest(void);
void PsxDrawInterpolatedTest(int k, int n);
/* The second player's game waits for the first's over the link (link.c): a picture between its frames for the
   split window, when the first player's game has shown the last one. */
void PsxLinkWaiting(void);

/* controls.c: scripted key and gamepad events (WIPEOUT_KEYS), fed to SDL's queue each field */
void PortInputScript(uint64_t field);

/* main.c: whether the whole track is drawn (game/include/portfar.h) */
int PortFarViewEnabled(void);
/* main.c: whether the ships it draws beyond the console's distance have their engine flares (far_flares) */
int PortFarFlaresEnabled(void);
/* main.c: how many fields a start-up logo screen is shown (0 with skip_logos) */
int PortLogoFields(int fields);
int PortStartupLoading(void); /* show startup loading messages unless both sequences are skipped */

/* Diagnostics */
void PortLog(const char *format, ...);
/* The pictures presented so far (video.c). */
int PortShownFrames(void);

#endif
