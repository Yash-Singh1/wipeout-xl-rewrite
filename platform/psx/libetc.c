/* Video timing: VSync, the vertical-blank callback and the scanline counter
   (root counter 1) the game times its frames with.

   The console shows 59.94 fields a second (NTSC), 262 scanlines each, or 50
   of 312 (PAL: the European release, region.c). The game waits for fields
   with VSync and measures a frame by the scanlines counted since it last
   cleared root counter 1 (GsClearVcount), stepping its menus and races by
   that count / the lines of a field. The clock here is that scanline
   count: VSync moves it to the start of the next field. The game's own work
   between fields takes no scanlines, so every frame measures as on a console
   that keeps up (the retail game's 30 frames a second); in real time the
   fields are also paced to the wall clock. */
#include <SDL3/SDL.h>
#include <stdio.h>
#include <stdlib.h>

#include "../platform.h"
#include "../settings.h"
#include "framecap.h"
#include "internal.h"
#include "../debug_ui.h"
#include "psx_io.h"
#include "../trace.h"
#include "../link.h"
#include "../region.h"
#include "psyq.h"

#define LINES_PER_FIELD (portPal ? 312 : 262)
#define FIELD_SECONDS (portPal ? 1.0 / 50 : 1.0 / 59.94)

static uint64_t lines;        /* scanlines since power-on */
static uint64_t counterBase;  /* lines when root counter 1 was cleared */
static uint64_t fields;
static void (*vblankCallback)(void);
static uint64_t startTicks;

uint64_t PsxFieldCount(void)
{
    return fields;
}

uint64_t PsxScanlines(void)
{
    return lines;
}

static int hurry; /* the second player's game starts up unseen: no waiting for the fields (link.c) */
static uint64_t paceField; /* the field the real-time pacing counts from (after such a start-up) */

/* The field scanout and extra interpolated pictures share one cap. Reserve the start time before
   rendering, so a slow picture consumes its budget rather than adding another full wait afterward. */
static uint64_t nextPresentation, presentationStarted;
static int presentationPending, presentationCap;
static uint64_t pictureCost = 2000000;

static uint64_t PresentationPeriod(void)
{
    int cap = !portConfig.fixedStep && PortLinkRole() != LINK_SLAVE && portSettings.frameRate == FRAME_RATE_CAPPED
                  ? SDL_max(portSettings.frameCap, 1) : 0;
    if (cap != presentationCap) {
        presentationCap = cap;
        nextPresentation = 0;
        presentationPending = 0;
    }
    return cap ? 1000000000ull / (uint64_t)cap : 0;
}

uint64_t PsxNextPresentation(void)
{
    return PresentationPeriod() ? nextPresentation : 0;
}

/* The moment a field ends (Pace waits for it): when the game's frame after it is drawn. */
static uint64_t FieldDue(void)
{
    return startTicks + (uint64_t)((fields - paceField) * FIELD_SECONDS * 1e9);
}

uint64_t PsxFrameStart(void)
{
    uint64_t now = SDL_GetTicksNS(), due;

    if (!startTicks || portConfig.fixedStep || PortLinkRole() == LINK_SLAVE) {
        return now;
    }
    due = FieldDue();
    return due <= now && now - due < (uint64_t)(FIELD_SECONDS * 1e9) ? due : now;
}

/* With VSync the display shows pictures at even steps, but the times they are drawn at are uneven: some
   wait for a refresh, some follow the game's work. Drawn for those times, the motion between the game's frames
   would jerk back and forth, so each picture is drawn for a clock that goes one refresh a picture and leans
   towards the real one. The step follows the pictures too (a display can slow down, or skip refreshes). */
static double steadyTime, steadyStep; /* the last picture's; 0: none */
static uint64_t pictureTime;          /* of the picture being drawn */

static int SteadyPictures(void)
{
    return portSettings.frameRate == FRAME_RATE_VSYNC && !portConfig.fixedStep && PortLinkRole() != LINK_SLAVE &&
           PsxInterpolationOn();
}

static double RefreshStep(void)
{
    double rate = PortDisplayRefresh();

    return 1e9 / (rate >= 20.0 ? rate : 60.0);
}

static uint64_t NextSteadyTime(void)
{
    double now = (double)SDL_GetTicksNS(), next = steadyTime + steadyStep, off = now - next;

    if (steadyTime <= 0.0 || off > steadyStep * 2.0 || off < -steadyStep * 2.0) {
        return (uint64_t)now;
    }
    return (uint64_t)(next + off * 0.1);
}

static void SteadyPictureShown(void)
{
    double refresh = RefreshStep(), next = steadyTime + steadyStep, off = (double)presentationStarted - next;

    if (steadyTime <= 0.0 || off > steadyStep * 2.0 || off < -steadyStep * 2.0) {
        steadyStep = refresh;
    } else {
        steadyStep = SDL_clamp(steadyStep + off * 0.005, refresh * 0.98, 5e7);
    }
    steadyTime = (double)pictureTime;
}

uint64_t PsxPictureTime(void)
{
    return presentationPending ? pictureTime : SDL_GetTicksNS();
}

int PsxBeginPresentation(void)
{
    uint64_t now, period = PresentationPeriod();

    if (presentationPending) return 1;
    now = SDL_GetTicksNS();
    if (period && now < nextPresentation) return 0;
    if (SteadyPictures()) {
        pictureTime = NextSteadyTime();
        if (startTicks && pictureTime >= FieldDue() && now < FieldDue()) return 0; /* the next field's */
    } else {
        steadyTime = 0.0;
        /* (a capped picture is for its slot, however late it starts) */
        pictureTime = period && nextPresentation && now < nextPresentation + period ? nextPresentation : now;
    }
    presentationStarted = now;
    presentationPending = 1;
    return 1;
}

void PsxDropPresentation(void)
{
    presentationPending = 0;
}

void PsxEndPresentation(void)
{
    uint64_t period = PresentationPeriod();
    if (!presentationPending) return;
    if (period) {
        /* Keep the cadence when a picture starts a little late; restarting the interval there
           accumulates render/scheduler jitter and turns a 60 cap into a much lower rate. */
        nextPresentation = nextPresentation && presentationStarted < nextPresentation + period
                               ? nextPresentation + period : presentationStarted + period;
    } else if (SteadyPictures()) {
        SteadyPictureShown();
    }
    presentationPending = 0;
}

static void Pace(void)
{
    uint64_t now, due;

    if (hurry) {
        startTicks = 0; /* the real-time fields start again from where the hurry ends */
        paceField = fields;
        return;
    }
    if (portConfig.fixedStep) {
        int k, n = PsxInterpolationTest();

        for (k = 1; k <= n && PsxCanInterpolate(); k++) {
            PsxDrawInterpolatedTest(k, n); /* tests: WIPEOUT_INTERPOLATE */
        }
        return;
    }
    if (!startTicks) {
        startTicks = SDL_GetTicksNS();
    }
    due = FieldDue();
    now = SDL_GetTicksNS();
    PortSwapInterval(portSettings.frameRate == FRAME_RATE_CONSOLE || portSettings.frameRate == FRAME_RATE_VSYNC ||
                     !PsxInterpolationOn());
    if (SteadyPictures() && PsxCanInterpolate() && now < due + 250000000ull) {
        /* one picture a refresh, as many as are for this field; showing one waits for the display */
        while (now < due + (uint64_t)steadyStep) {
            uint64_t time = NextSteadyTime(), ahead = (uint64_t)(steadyStep / 2.0);

            if (time >= due) {
                break;
            }
            if (time > now + ahead) {
                SDL_DelayPrecise(time - now - ahead); /* (a display that does not make it wait, or not yet) */
            }
            PsxDrawInterpolated();
            now = SDL_GetTicksNS();
        }
        if (now < due) {
            SDL_DelayPrecise(due - now);
        }
    } else if (due > now && PsxCanInterpolate()) {
        /* frame interpolation: pictures between the game's frames until the field is due, as many as the
           settings allow (each waits for the display's refresh with VSync) */
        while ((now = SDL_GetTicksNS()) < due) {
            uint64_t next = PsxNextPresentation();

            if (next > now || (portSettings.frameRate != FRAME_RATE_UNCAPPED && now + pictureCost / 2 > due)) {
                /* not yet (the cap), or no time for one before the field: the game's time comes first (half a picture
                   late at most: sleeping the rest of the field instead left the display idle for up to a picture) */
                SDL_DelayPrecise(((next > now && next < due) ? next : due) - now);
                continue;
            }
            /* Uncapped pictures can cross a field deadline. Field services late
               fields without presenting again, keeping simulation time while
               using the renderer's throughput rather than the field's gaps. */
            PsxDrawInterpolated();
            /* what a picture takes, drawing and showing it (with VSync, the wait for the display's refresh) */
            pictureCost = (pictureCost * 7 + (SDL_GetTicksNS() - now)) / 8;
        }
    } else if (due > now) {
        SDL_DelayPrecise(due - now);
    } else if (now - due > 250000000ull) {
        /* far behind (the host stalled): don't rush to catch up */
        startTicks += now - due;
    }
}

/* One field passes. */
static void Field(void)
{
    lines = (lines / LINES_PER_FIELD + 1) * LINES_PER_FIELD;
    fields++;
    hurry = PortLinkField();
    PsxIoField(fields);
    if (vblankCallback) {
        vblankCallback();
    }
    /* Rendering can take longer than a field. Service overdue fields without presenting again,
       so GPU load reduces displayed frames rather than slowing the simulation clock. The slave
       is paced by its master, and deterministic captures must still include every field. */
    if (!startTicks || portConfig.fixedStep || PortLinkRole() == LINK_SLAVE ||
        SDL_GetTicksNS() <= FieldDue() + (uint64_t)(0.5 * FIELD_SECONDS * 1e9)) {
        uint64_t began = SDL_GetTicksNS();
        int shown = PortShownFrames();
        PsxShowDisplay();
        /* Mandatory field pictures keep the estimate fresh even when it is too
           high to admit an extra picture. Otherwise one stall can suppress
           interpolation forever, since only extra pictures used to update it. */
        if (PortShownFrames() != shown) {
            pictureCost = (pictureCost * 7 + (SDL_GetTicksNS() - began)) / 8;
        }
    }
    if (!PortPumpEvents()) {
        exit(0);
    }
    {
        /* tests: WIPEOUT_FRAMECAP_SAVE_AT=n saves the frame recorder's frames at picture n */
        static int saveAt = -1;

        if (saveAt < 0) {
            const char *value = SDL_getenv("WIPEOUT_FRAMECAP_SAVE_AT");
            saveAt = value ? SDL_atoi(value) : 0;
        }
        if (saveAt > 0 && PortShownFrames() >= saveAt) {
            FrameCapSave();
            saveAt = 0; /* (once: with pictures between frames the count passes it within a field) */
        }
    }
    {
        /* tests: WIPEOUT_FRAMECAP_FREEZE_AT=n freezes as Tab does at picture n */
        static int freezeAt = -1;

        if (freezeAt < 0) {
            const char *value = SDL_getenv("WIPEOUT_FRAMECAP_FREEZE_AT");
            freezeAt = value ? SDL_atoi(value) : 0;
        }
        if (freezeAt > 0 && PortShownFrames() >= freezeAt) {
            FrameCapToggleFreeze();
            DebugUiShowRecorder();
            freezeAt = 0; /* (once) */
        }
    }
    {
        /* tests: WIPEOUT_FRAMECAP_TAB_AT=a,b presses Tab at pictures a and b (and with WIPEOUT_DEBUG_UI opens the
           console after b, as ~ would) */
        static int tabAt[2] = {-1, -1};

        if (tabAt[0] < 0) {
            const char *value = SDL_getenv("WIPEOUT_FRAMECAP_TAB_AT");

            tabAt[0] = tabAt[1] = 0;
            if (value) {
                SDL_sscanf(value, "%d,%d", &tabAt[0], &tabAt[1]);
            }
        }
        if ((tabAt[0] > 0 && PortShownFrames() == tabAt[0]) || (tabAt[1] > 0 && PortShownFrames() == tabAt[1])) {
            DebugUiTab();
            if (PortShownFrames() == tabAt[1] && SDL_getenv("WIPEOUT_DEBUG_UI")) {
                DebugUiShowRecorder();
            }
        }
    }
    /* Tab (the frame recorder): the game waits here, silent, while the window and the debug console go on */
    if (FrameCapFrozen()) {
        PsxAudioDevicePause(true);
        while (FrameCapFrozen()) {
            PsxShowDisplay();
            if (!PortPumpEvents()) {
                exit(0);
            }
            SDL_Delay(16);
        }
        PsxAudioDevicePause(false);
    }
}

void PsxVBlank(void)
{
    Field();
    Pace();
    if (portConfig.frameLimit && fields >= (uint64_t)portConfig.frameLimit) {
        fprintf(stderr, "%d pictures shown in %llu fields\n", PortShownFrames(), (unsigned long long)fields); /* tests */
        PortDumpVram();
        exit(0);
    }
}

void PsxPassFields(void)
{
    static int passing; /* (a field's vblank callback may read the disc itself) */
    uint64_t now, due;

    if (portConfig.fixedStep || passing) {
        return;
    }
    if (!startTicks) {
        startTicks = SDL_GetTicksNS();
    }
    now = SDL_GetTicksNS();
    due = startTicks + (uint64_t)((fields + 1 - paceField) * FIELD_SECONDS * 1e9);
    if (due + 250000000ull < now) {
        startTicks += now - due; /* far behind (the host stalled): one field, not a rush to catch up, as Pace */
    }
    passing = 1;
    while (startTicks + (uint64_t)((fields + 1 - paceField) * FIELD_SECONDS * 1e9) <= now) {
        Field();
    }
    passing = 0;
}

/* VSync(0) waits for the next field, VSync(n) for n fields; VSync(1) returns
   the scanline within the current field and VSync(-1) the field count,
   without waiting. */
int VSync(int mode)
{
    int i;

    if (mode < 0) {
        return (int)fields;
    }
    if (mode == 1) {
        return (int)(lines % LINES_PER_FIELD);
    }
    if (mode == 0) {
        mode = 1;
    }
    for (i = 0; i < mode; i++) {
        PsxVBlank();
    }
    return (int)(lines % LINES_PER_FIELD);
}

int VSyncCallback(void (*f)(void))
{
    if (vblankCallback && !f) {
        PortLoadingEnds(); /* lockstep tests: the console's number of loading frames */
    }
    vblankCallback = f;
    if (f) {
        PortLoadingStarts();
    }
    return 0;
}

/* Lockstep tests (WIPEOUT_VCOUNTS): the counter values a console recording
   read, one per line in call order. Each read moves the clock to the time
   the console measured, running the fields that passed meanwhile, so the
   port takes the console's slow frames and draws the same random seeds. */
static int *replayVcounts;
static size_t replayCount, replayNext;

static void LoadVcounts(void)
{
    const char *path = SDL_getenv("WIPEOUT_VCOUNTS");
    size_t capacity = 0;
    FILE *f;
    int value;

    replayCount = 0;
    if (!path) {
        return;
    }
    f = fopen(path, "r");
    if (!f) {
        fprintf(stderr, "libetc: cannot read %s\n", path);
        exit(1);
    }
    while (fscanf(f, "%d", &value) == 1) {
        if (replayCount == capacity) {
            capacity = capacity ? capacity * 2 : 4096;
            replayVcounts = SDL_realloc(replayVcounts, capacity * sizeof(*replayVcounts));
        }
        replayVcounts[replayCount++] = value;
    }
    fclose(f);
}

/* GsGetVcount / GsClearVcount: root counter 1 counting scanlines (16 bits). */
static int ReadVcount(void);

int GsGetVcount(void)
{
    int value = ReadVcount();

    PortTraceReturn(0x80082090u, (uint32_t)value);
    PortRecordVcount(value);
    return value;
}

static int ReadVcount(void)
{
    static int loaded;

    if (!loaded) {
        loaded = 1;
        LoadVcounts();
    }
    if (replayNext < replayCount) {
        int value = replayVcounts[replayNext++];
        uint64_t due = counterBase + (uint64_t)value;

        while (lines / LINES_PER_FIELD < due / LINES_PER_FIELD) {
            PsxVBlank();
        }
        if (due > lines) {
            lines = due;
        }
        if (replayNext == replayCount) {
            PortLog("libetc: the recording's counter reads are used up\n");
        }
        return value;
    }
    return (int)((lines - counterBase) & 0xFFFF);
}

void GsClearVcount(void)
{
    counterBase = lines;
}

void GsInitVcount(void)
{
    counterBase = lines;
}
