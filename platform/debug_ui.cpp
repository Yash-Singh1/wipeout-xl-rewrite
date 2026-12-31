// The debug console: the ~ key (below Esc) opens it over the whole game window (Dear ImGui). It shows the frame rates and
// changes the settings (settings.h), which are saved as they change: the frame-rate overlay, the draw
// distance and its fade, the frame rate, widescreen, the intro movie, full screen, and where the settings and the
// memory cards live. Not in the tests' hidden runs.
#include <SDL3/SDL.h>
#include "render/state.h"
#include "render/imgui.h"

#include <stdio.h>
#include <initializer_list>
#include <string.h>

#include "imgui.h"
#include "backends/imgui_impl_sdl3.h"

extern "C" {
#include "debug_ui.h"
#include "flight.h"
#include "discimage.h"
#include "folder.h"
#include "mobile.h"
#include "touch.h"
#include "hdtex.h"
#include "region.h"
#include "pc.h"
#include "saturn.h"
#include "music.h"
#include "saves.h"
#include "original.h"
#include "platform.h"
#include "psx/pad.h"
#include "settings.h"
#include "updates.h"
#include "trace.h"
#include "psx/framecap.h"
#include "psx/disc.h"
#include "psx/gpu.h"
#include "psx/psx_io.h"
}

static SDL_Window *window;
static ImGuiStyle baseStyle; /* the style at a scale of 1 (FitToWindow) */
static bool ready, consoleOpen;
static ImFont *viewportFont;
static char saveDirEdit[1024];
static char discDirEdit[1024];
static char discDirMessage[1100];   // why the folder typed is not used
static char originalEdit[1024];     // the original Wipeout's disc image or folder, as typed or chosen
static char originalMessage[300];   // what opening it found
static char musicEdit[1024];        // the music folder, as typed or chosen
static char musicMessage[300];      // what opening it found
static char n64Edit[1024];          // Wipeout 64's cartridge image, as typed or chosen
static char n64Message[300];        // what opening it found
static char packEdit[1024];         // the HD texture pack, as typed or chosen
static char packMessage[300];       // what opening it found
static char discEdit[1024];         // the Wipeout XL disc image, as typed or chosen
static char discMessage[300];       // what checking it found
static SDL_Mutex *pickLock;         // the file dialog may answer from a thread of its own
static bool showRecorder; // Tab brings the Recorder tab up
// the frame viewer's pixel, in the console's columns and rows (left of 0 and beyond 319: widescreen's sides)
static bool picked;
static int pickX, pickY;
static bool testHover; // tests: where the pointer is taken to be over the picture
static int testHoverX, testHoverY;
static uint64_t recordingStopped; // when a RECORD_WITH_TAB recording stopped: the overlay says so a while

// the rates, over the last half second
static uint64_t rateStart, presents, swapsAtStart;
static float presentRate, gameRate;
static float frameTimes[120];
static int frameTimeNext;
static uint64_t lastPresent;

extern "C" void DebugUiInit(SDL_Window *w, void *context)
{
    window = w;
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO &io = ImGui::GetIO();
    io.Fonts->AddFontDefault();
    // Use the platform typeface when installed. Keep the debug console's
    // bitmap face and use the embedded scalable face on other platforms.
    const char *typefaces[] = {"/System/Library/Fonts/Supplemental/Arial.ttf",
                              "C:/Windows/Fonts/segoeui.ttf", "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf"};
    viewportFont = nullptr;
    for (const char *path : typefaces) {
        if (SDL_GetPathInfo(path, nullptr)) {
            viewportFont = io.Fonts->AddFontFromFileTTF(path, 15);
            if (viewportFont) break;
        }
    }
    if (!viewportFont) viewportFont = io.Fonts->AddFontDefaultVector();
    io.IniFilename = nullptr; // the console keeps no layout file
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    ImGui::StyleColorsDark();
    ImGuiStyle &style = ImGui::GetStyle();
    style.WindowRounding = 6.0f;
    style.FrameRounding = 4.0f;
    style.Colors[ImGuiCol_WindowBg].w = 0.92f;
    baseStyle = style;
    ImGui_ImplSDL3_InitForOther(w);
    ImGui_ImplSDL3_SetGamepadMode(ImGui_ImplSDL3_GamepadMode_AutoAll);
    RenderImGuiInit();
    SDL_strlcpy(saveDirEdit, portSettings.saveDir, sizeof(saveDirEdit));
    SDL_strlcpy(discDirEdit, portSettings.discDir, sizeof(discDirEdit));
    SDL_strlcpy(originalEdit, portSettings.originalPath, sizeof(originalEdit));
    SDL_strlcpy(discEdit, portSettings.discPath[0] ? portSettings.discPath : (portConfig.discGiven ? portConfig.discGiven : ""),
                sizeof(discEdit));
    pickLock = SDL_CreateMutex();
    consoleOpen = SDL_getenv("WIPEOUT_DEBUG_CONSOLE") != nullptr;
    ready = true;
}

extern "C" void DebugUiShutdown(void)
{
    if (!ready) {
        return;
    }
    RenderImGuiShutdown();
    ImGui_ImplSDL3_Shutdown();
    ImGui::DestroyContext();
    ready = false;
}

extern "C" void DebugUiShowRecorder(void)
{
    consoleOpen = true;
    showRecorder = true;
    // tests: WIPEOUT_FRAMECAP_PICK=x,y picks a pixel of the newest shown frame
    const char *pick = SDL_getenv("WIPEOUT_FRAMECAP_PICK");
    if (pick) {
        picked = SDL_sscanf(pick, "%d,%d", &pickX, &pickY) == 2;
    }
    // and WIPEOUT_FRAMECAP_HOVER=x,y shows the magnifier at a pixel
    const char *hover = SDL_getenv("WIPEOUT_FRAMECAP_HOVER");
    if (hover) {
        testHover = SDL_sscanf(hover, "%d,%d", &testHoverX, &testHoverY) == 2;
    }
}

// Tab: the frame recorder freezes the game on the last seconds of drawing, or resumes; or starts and stops a
// recording (the settings say which)
extern "C" void DebugUiTab(void)
{
    bool wasTaking = FrameCapTaking();

    FrameCapTab();
    if (FrameCapFrozen()) {
        DebugUiShowRecorder();
    } else if (wasTaking && !FrameCapTaking()) {
        showRecorder = true; // the console opens on the recording
        recordingStopped = SDL_GetTicks();
    }
}

extern "C" int DebugUiOpen(void)
{
    return ready && (consoleOpen || PortUpdateAvailable());
}

extern "C" void DebugUiSetOpen(int on)
{
    consoleOpen = ready && on;
}

extern "C" int DebugUiEvent(const SDL_Event *event)
{
    if (!ready) {
        return 0;
    }
    if (event->type == SDL_EVENT_KEY_DOWN && event->key.scancode == SDL_SCANCODE_GRAVE && !event->key.repeat && !PortUpdateAvailable()) {
        consoleOpen = !consoleOpen;
        return 1;
    }
    if (event->type == SDL_EVENT_KEY_DOWN && event->key.scancode == SDL_SCANCODE_TAB && !event->key.repeat && !PortUpdateAvailable()) {
        DebugUiTab();
        return 1;
    }
    if (!consoleOpen && !PortUpdateAvailable()) {
        if (portFlight.active && (!portFlight.hidden || portFlight.pixels)) {
            ImGui_ImplSDL3_ProcessEvent(event);
            if (event->type == SDL_EVENT_KEY_DOWN && (ImGui::GetIO().WantTextInput ||
                (event->key.scancode == SDL_SCANCODE_ESCAPE && ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopup)))) return 1;
        }
        return 0;
    }
    ImGui_ImplSDL3_ProcessEvent(event);
    // while open the keyboard and mouse are the console's; key releases still reach the game, so no
    // key stays held
    switch (event->type) {
    case SDL_EVENT_KEY_DOWN:
    case SDL_EVENT_TEXT_INPUT:
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
    case SDL_EVENT_MOUSE_BUTTON_UP:
    case SDL_EVENT_MOUSE_MOTION:
    case SDL_EVENT_MOUSE_WHEEL:
        return 1;
    default:
        return 0;
    }
}

/* A message in colour, wrapped at the window's edge (a path or an explanation can be longer than the window). */
static void TextWrappedColored(const ImVec4 &colour, const char *format, ...)
{
    va_list args;

    ImGui::PushStyleColor(ImGuiCol_Text, colour);
    va_start(args, format);
    ImGui::TextWrappedV(format, args);
    va_end(args);
    ImGui::PopStyleColor();
}

static void OpenFolder(const char *folder)
{
    char url[1200];

    SDL_snprintf(url, sizeof(url), "file://%s", folder);
    SDL_OpenURL(url);
}

static void Changed(void)
{
    PortSettingsSave();
}

static void Rates(void)
{
    uint64_t now = SDL_GetTicksNS();

    if (lastPresent) {
        frameTimes[frameTimeNext] = (float)((now - lastPresent) / 1e6);
        frameTimeNext = (frameTimeNext + 1) % IM_ARRAYSIZE(frameTimes);
    }
    lastPresent = now;
    presents++;
    if (!rateStart) {
        rateStart = now;
        swapsAtStart = PortGameFrames();
        presents = 0;
    } else if (now - rateStart >= 1000000000ull) { // (a whole second: PAL's 25 frames are 12.5 in half of one)
        double seconds = (now - rateStart) / 1e9;
        presentRate = (float)(presents / seconds);
        gameRate = (float)((PortGameFrames() - swapsAtStart) / seconds);
        rateStart = now;
        swapsAtStart = PortGameFrames();
        presents = 0;
    }
}

static void FpsOverlay(void)
{
    ImGui::SetNextWindowPos(ImVec2(8, 8), ImGuiCond_Always);
    ImGui::SetNextWindowBgAlpha(0.55f);
    ImGui::Begin("##fps", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoInputs |
                     ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav);
    ImGui::Text("%.0f fps  (game %.0f)", presentRate, gameRate);
    ImGui::End();
}

// The recording's length: its game frames, 30 a second (the pictures between them add none).
static float RecordedSeconds(void)
{
    int i, frames = 0;

    for (i = 0; i < FrameCapFrameCount(); i++) {
        frames += FrameCapFrameAt(i)->between <= 0.0f;
    }
    return frames / 30.0f;
}

// While a RECORD_WITH_TAB recording is made (and a while after it stops), with the console closed: in the corner.
static bool RecorderNoteWanted(void)
{
    return !consoleOpen && (FrameCapTaking() || (recordingStopped && SDL_GetTicks() - recordingStopped < 4000));
}

static void RecorderNote(void)
{
    const ImGuiViewport *view = ImGui::GetMainViewport();

    ImGui::SetNextWindowPos(ImVec2(view->WorkPos.x + view->WorkSize.x - 8, view->WorkPos.y + 8), ImGuiCond_Always,
                            ImVec2(1.0f, 0.0f));
    ImGui::SetNextWindowBgAlpha(0.55f);
    ImGui::Begin("##recording", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoInputs |
                     ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav);
    if (FrameCapTaking()) {
        ImGui::TextColored(ImVec4(1.0f, 0.25f, 0.25f, 1.0f), "REC");
        ImGui::SameLine();
        ImGui::Text("%.1f s   (Tab stops)", RecordedSeconds());
    } else {
        ImGui::Text("Recorded %.1f s: ~ shows it (the console's Recorder tab)", RecordedSeconds());
    }
    ImGui::End();
}

// ---- the frame recorder's viewer (psx/framecap.h) ----

static int frameShown = -1;
static uint32_t frameShownNumber;   // ... its number (while a recording grows the oldest frames make way)
static bool followNewest = true;    // while recording: the newest frame, as each comes in
static bool uploaded;               // the picture in frameTexture: of frame uploadedNumber, as uploadedShown
static uint32_t uploadedNumber;
static int uploadedShown;
static bool uploadedHad;            // ... and whether it had its picture then (a recording being made: compressed later)
static float pictureZoom;           // the picture's pixels per console pixel; 0: as large as fits
static float pictureRoom;           // the height dragged for the picture above the list (0: as the layout gives)
static RgHandle frameTexture;
static int pickHit = -1;

// The recorded picture: its pixels sharp when larger than the screen's, else smoothed through its mipmaps (the
// backend samples linearly unless told otherwise).
static void PixelImage(ImVec2 size, ImVec2 uv0, ImVec2 uv1, bool smooth)
{
    ImGuiPlatformIO &io = ImGui::GetPlatformIO();
    ImDrawList *draw = ImGui::GetWindowDrawList();

    if (smooth && io.DrawCallback_SetSamplerLinear) {
        draw->AddCallback(io.DrawCallback_SetSamplerLinear, nullptr);
    } else if (io.DrawCallback_SetSamplerNearest) {
        draw->AddCallback(io.DrawCallback_SetSamplerNearest, nullptr);
    }
    ImGui::Image((ImTextureID)(intptr_t)frameTexture, size, uv0, uv1);
    if (io.DrawCallback_SetSamplerLinear) {
        draw->AddCallback(io.DrawCallback_SetSamplerLinear, nullptr);
    }
}
static FrameCapHit hits[256];
static int hitCount;

static const char *PrimName(const FrameCapPrim *p, char *out, size_t size)
{
    static const char *const kinds[] = {"polygon", "line", "rectangle", "fill"};

    if (p->kind == FRAMECAP_POLYGON) {
        SDL_snprintf(out, size, "%s%s%d%s%s", p->code & 0x10 ? "G" : "F", p->code & 0x04 ? "T" : "", p->count,
                     p->code & 0x02 ? " semi" : "", p->code & 0x01 ? " raw" : "");
    } else {
        SDL_snprintf(out, size, "%s%s", kinds[p->kind & 3], p->kind != FRAMECAP_FILL && (p->code & 0x02) ? " semi" : "");
    }
    return out;
}

static void Explain(const FrameCapPrim *p, const FrameCapHit *h, char *out, size_t size)
{
    static const char *const blends[] = {"B/2+F/2", "B+F", "B-F (subtracts)", "B+F/4"};
    size_t n = 0;

    out[0] = 0;
    if (h->skipped) {
        n += SDL_snprintf(out + n, size - n, "NOT DRAWN (%s); ",
                          p->flags & FRAMECAP_DROPPED ? "dropped" : "over the GPU's 1023x511 limit");
    }
    if (h->transparent) {
        n += SDL_snprintf(out + n, size - n, "transparent texel: what is below shows; ");
    }
    if (p->draw.semi == 4) {
        n += SDL_snprintf(out + n, size - n, "Saturn checkerboard mesh; ");
    } else if (p->draw.semi >= 0 && p->kind != FRAMECAP_FILL) {
        n += SDL_snprintf(out + n, size - n, "blend %s; ", blends[p->draw.semi & 3]);
    }
    if (h->alpha < 254.5f && p->kind != FRAMECAP_FILL) {
        n += SDL_snprintf(out + n, size - n, "faded to %.0f%%; ", h->alpha / 2.55f);
    }
    if (p->flags & FRAMECAP_FAR) {
        n += SDL_snprintf(out + n, size - n, "port's far view; ");
    }
    if (p->kind == FRAMECAP_POLYGON && !(p->flags & FRAMECAP_PRECISE)) {
        n += SDL_snprintf(out + n, size - n, "no precise corners (affine); ");
    }
    if (!h->skipped && !h->transparent && h->r + h->g + h->b < 24) {
        n += SDL_snprintf(out + n, size - n, "writes BLACK; ");
    }
}

static void Pick(int frame)
{
    const FrameCapFrame *f = FrameCapFrameAt(frame);

    hitCount = 0;
    pickHit = -1;
    if (f && picked) {
        hitCount = FrameCapHits(frame, f->areaX + pickX, f->areaY + pickY, hits, IM_ARRAYSIZE(hits));
        pickHit = hitCount - 1; // the topmost
    }
}

/* The polygon's corners moved out from its edges by `away` (the outline drawn there, `away` thick, lies outside it):
   each along the two edges' outward normals, a sharp corner no further than three times `away`. One without area (a
   line seen edge on) grows about its middle. */
static void OutsideOutline(ImVec2 *points, int count, float away)
{
    ImVec2 out[4], middle(0, 0);
    float area = 0;
    int i;

    for (i = 0; i < count; i++) {
        const ImVec2 &p = points[i], &q = points[(i + 1) % count];
        area += p.x * q.y - q.x * p.y;
        middle.x += p.x / count;
        middle.y += p.y / count;
    }
    for (i = 0; i < count; i++) {
        const ImVec2 &before = points[(i + count - 1) % count], &p = points[i], &after = points[(i + 1) % count];
        float ex = p.x - before.x, ey = p.y - before.y, fx = after.x - p.x, fy = after.y - p.y;
        float el = SDL_sqrtf(ex * ex + ey * ey), fl = SDL_sqrtf(fx * fx + fy * fy);

        if (SDL_fabsf(area) < 1.0f || el < 0.01f || fl < 0.01f) {
            float dx = p.x - middle.x, dy = p.y - middle.y, l = SDL_sqrtf(dx * dx + dy * dy);

            out[i] = l > 0.01f ? ImVec2(p.x + dx / l * away * 1.5f, p.y + dy / l * away * 1.5f)
                               : ImVec2(p.x - away, p.y - away);
            continue;
        }
        // outward: to the right of the edges' direction when the corners go clockwise on the screen (area > 0)
        float side = area > 0 ? 1.0f : -1.0f;
        float nx = (-ey / el + -fy / fl) * -side, ny = (ex / el + fx / fl) * -side;
        float nl = SDL_sqrtf(nx * nx + ny * ny);
        float along = nl > 0.01f ? SDL_min(away * 2.0f / nl, away * 3.0f) : away;

        out[i] = nl > 0.01f ? ImVec2(p.x + nx / nl * along, p.y + ny / nl * along) : p;
    }
    for (i = 0; i < count; i++) {
        points[i] = out[i];
    }
}

static void RecorderTab(void)
{
    static const char *const modes[] = {"Off", "Keep the last 3 seconds (Tab freezes the game)",
                                        "Record with Tab (Tab starts and stops; the game goes on)"};
    static int shownGeneration = -1;
    int mode = FrameCapMode();
    int total = FrameCapFrameCount();
    float ui = ImGui::GetIO().FontGlobalScale;
    const ImVec4 note(1.0f, 0.8f, 0.3f, 1.0f);

    if (ImGui::Combo("Frame recorder", &mode, modes, IM_ARRAYSIZE(modes))) {
        portSettings.recordFrames = mode;
        FrameCapClear();
        Changed();
    }
    if (mode != RECORD_OFF) {
        int rate = portSettings.recordRate ? portSettings.recordRate : 60;
        if (ImGui::SliderInt("Frames per second, up to", &rate, 30, 240)) {
            portSettings.recordRate = rate;
            FrameCapClear();
            Changed();
        }
    }
    if (mode == RECORD_LAST_SECONDS && FrameCapFrozen()) {
        ImGui::TextColored(note, "Frozen. Tab resumes the game.");
    } else if (mode == RECORD_WITH_TAB && FrameCapTaking()) {
        ImGui::TextColored(note, "Recording: %d frames so far. Tab stops.", total);
    } else if (mode == RECORD_WITH_TAB) {
        if (FrameCapViewable() && ImGui::Button("Save this recording")) {
            FrameCapSave();
        }
    }
    if (FrameCapSavedDir()) {
        ImGui::TextWrapped("Saved to %s", FrameCapSavedDir());
        if (ImGui::Button("Show saved frames")) {
            OpenFolder(FrameCapSavedDir());
        }
    }
    // a recording holding still, or one being made (its frames come in as the game goes on)
    bool live = FrameCapTaking();
    if (!FrameCapViewable() && !(live && total > 0)) {
        frameShown = -1;
        return;
    }
    if (shownGeneration != FrameCapGeneration()) {
        // another recording: from its newest frame, its picture uploaded afresh
        shownGeneration = FrameCapGeneration();
        frameShown = -1;
        uploaded = false;
        followNewest = true;
    }
    ImGui::Separator();
    // Hidden and unfinished draws have no displayed image. Keep them in the saved
    // diagnostic data, but stepping the picture viewer visits presented frames only.
    static ImVector<int> visibleFrames;
    visibleFrames.resize(0);
    for (int i = 0; i < total; i++) {
        if (FrameCapPictureReady(i)) visibleFrames.push_back(i);
    }
    int usable = visibleFrames.Size;
    if (!usable) {
        ImGui::TextDisabled("Waiting for the first frame...");
        return;
    }
    int position = usable - 1;
    if (frameShown >= 0 && !followNewest) {
        position = 0;
        for (int i = usable - 1; i >= 0; i--) {
            if (FrameCapFrameAt(visibleFrames[i])->number == frameShownNumber) {
                position = i;
                break;
            }
        }
    }
    // , and . step back and forward a frame (held: on and on), as the arrows do
    int step = 0;
    if (ImGui::ArrowButton("##previous", ImGuiDir_Left)) {
        step = -1;
    }
    ImGui::SameLine();
    if (ImGui::ArrowButton("##next", ImGuiDir_Right)) {
        step = 1;
    }
    if (!ImGui::GetIO().WantTextInput) {
        if (ImGui::IsKeyPressed(ImGuiKey_Comma)) {
            step = -1;
        }
        if (ImGui::IsKeyPressed(ImGuiKey_Period)) {
            step = 1;
        }
    }
    bool changed = step != 0;
    position = SDL_clamp(position + step, 0, usable - 1);
    ImGui::SameLine();
    ImGui::SetNextItemWidth(-1);
    char sliderLabel[64];
    int number = position + 1; // (counted from 1)
    SDL_snprintf(sliderLabel, sizeof(sliderLabel), live ? "frame %%d / %d (recording)" : "frame %%d / %d", usable);
    if (ImGui::SliderInt("##frame", &number, 1, usable, sliderLabel)) {
        position = number - 1;
        changed = true;
    }
    if (changed || position >= usable - 1) {
        followNewest = live && position >= usable - 1; // back at the newest: following it again
    }
    frameShown = visibleFrames[position];
    const FrameCapFrame *f = FrameCapFrameAt(frameShown);
    frameShownNumber = f->number;

    // the room for the picture (below this line) and the pixel's primitives
    ImVec2 room = ImGui::GetContentRegionAvail();
    room.y -= ImGui::GetFrameHeightWithSpacing();
    bool beside = room.x > 1000 * ui;
    int picturePixelsW = 0, picturePixelsH = 0;
    const uint8_t *picture = f->shown ? FrameCapPicture(frameShown, &picturePixelsW, &picturePixelsH) : nullptr;
    bool hasPicture = picture != nullptr;
    if (FrameCapPictureSkipped(frameShown))
        TextWrappedColored(note, "Preview skipped because recording was busy. Frame inspection data is available.");
    // pictureW: the picture's console columns (its pixels are pictureScale times as many each way)
    int pictureScale = SDL_max(f->pictureScale, 1);
    int pictureW = f->pictureW / pictureScale, pictureX = f->pictureX;
    int pictureH = f->pictureH / pictureScale; // (PAL's 256 lines)
    // below the picture, the pixel's primitives: at least a few rows and the details (zoomed in, the picture
    // takes the rest)
    float below = SDL_min(240 * ui, room.y * 0.35f), belowZoomed = SDL_min(170 * ui, room.y * 0.3f);
    float splitter = 8 * ui; // (the bar between them, dragged to give the picture more room or less)
    float paneW = beside ? room.x * 0.5f : room.x, paneH = beside ? room.y : room.y - below - splitter;
    if (!beside && pictureRoom > 0) {
        paneH = SDL_clamp(pictureRoom, 100 * ui, SDL_max(100 * ui, room.y - splitter - 60 * ui));
    }
    float fit = SDL_max(0.5f, SDL_min(paneW / pictureW, paneH / (float)pictureH));

    // zoom first, the frame's description after it: steps of whole and half pixels (smaller than the console's too),
    // or as large as fits
    static const float levels[] = {0.5f, 0.75f, 1, 1.5f, 2, 2.5f, 3, 4, 5, 6, 8, 10, 12, 16, 20, 24, 32};
    float current = pictureZoom > 0 ? pictureZoom : fit;
    if (ImGui::Button(" - ##zoomout")) {
        int i = IM_ARRAYSIZE(levels) - 1;
        while (i > 0 && levels[i] >= current * 0.99f) {
            i--;
        }
        pictureZoom = levels[i];
    }
    ImGui::SameLine();
    if (ImGui::Button(" + ##zoomin")) {
        int i = 0;
        while (i < IM_ARRAYSIZE(levels) - 1 && levels[i] <= current * 1.01f) {
            i++;
        }
        pictureZoom = levels[i];
    }
    ImGui::SameLine();
    if (ImGui::Button("Fit##zoom")) {
        pictureZoom = 0;
    }
    ImGui::SameLine();
    float labelAt = ImGui::GetCursorPosX();
    ImGui::TextDisabled("%.1fx%s", pictureZoom > 0 ? pictureZoom : fit, pictureZoom > 0 ? "" : " (fits)");
    // the frame's description after the widest the zoom's label gets (nothing on the line moves as either changes)
    ImGui::SameLine(labelAt + ImGui::CalcTextSize("32.0x (fits)").x + ImGui::GetStyle().ItemSpacing.x * 2);
    if (f->between > 0.0f) {
        ImGui::Text("between game frames %llu and %llu (%.0f%%), %d primitives   (, and . step)",
                    (unsigned long long)f->gameFrame - 1, (unsigned long long)f->gameFrame, f->between * 100.0f, f->count);
    } else {
        ImGui::Text("game frame %llu, %d primitives, %s   (, and . step)", (unsigned long long)f->gameFrame, f->count,
                    f->shown ? "shown" : "never shown");
    }


    // the picture; a click picks the pixel
    if (!frameTexture) {
        RgGenTextures(1, &frameTexture);
        RgBindTexture(RG_TEXTURE_2D, frameTexture);
        RgTexParameteri(RG_TEXTURE_2D, RG_TEXTURE_MIN_FILTER, RG_NEAREST);
        RgTexParameteri(RG_TEXTURE_2D, RG_TEXTURE_MAG_FILTER, RG_NEAREST);
    }
    // the picture: the console's 320 columns, and with widescreen the sides (from column `pictureX`)
    if (!uploaded || uploadedNumber != f->number || uploadedShown != f->shown || uploadedHad != hasPicture) {
        static uint8_t black[320 * 256 * 3];
        RgBindTexture(RG_TEXTURE_2D, frameTexture);
        RgPixelStorei(RG_UNPACK_ALIGNMENT, 1);
        RgTexImage2D(RG_TEXTURE_2D, 0, RG_RGB8, hasPicture ? picturePixelsW : 320, hasPicture ? picturePixelsH : GPU_LINES, 0,
                     RG_RGB, RG_UNSIGNED_BYTE, hasPicture ? picture : black);
        RgGenerateMipmap(RG_TEXTURE_2D); // for the picture shown smaller than it is
        RgTexParameteri(RG_TEXTURE_2D, RG_TEXTURE_MIN_FILTER, RG_LINEAR_MIPMAP_LINEAR);
        RgPixelStorei(RG_UNPACK_ALIGNMENT, 2);
        uploaded = true;
        uploadedNumber = f->number;
        uploadedShown = f->shown;
        uploadedHad = hasPicture;
        Pick(frameShown);
    }
    // a middle click anywhere in the console lets go of the picked pixel
    if (picked && ImGui::IsMouseClicked(ImGuiMouseButton_Middle) &&
        ImGui::IsWindowHovered(ImGuiHoveredFlags_RootAndChildWindows)) {
        picked = false;
        Pick(frameShown);
    }
    // the picture as large as fits or as zoomed (in a pane of its own that scrolls when it is larger), the picked
    // pixel's primitives beside it (in a narrow window below it)
    float zoom = pictureZoom > 0 ? pictureZoom : fit;
    if (!beside && pictureZoom > 0 && pictureRoom <= 0) {
        paneH = SDL_max(paneH, room.y - belowZoomed - splitter); // zoomed in: as tall as it gets, the list smaller
    }
    ImGui::BeginChild("##picture", ImVec2(paneW, paneH),
                      ImGuiChildFlags_None, ImGuiWindowFlags_HorizontalScrollbar);
    ImVec2 origin = ImGui::GetCursorScreenPos();
    PixelImage(ImVec2(pictureW * zoom, pictureH * zoom), ImVec2(0, 0), ImVec2(1, 1), zoom < pictureScale);
    bool hovered = ImGui::IsItemHovered();
    if (hovered || testHover) {
        ImVec2 m = ImGui::GetMousePos();
        // the picture's column and row, then the console's
        int px = hovered ? (int)((m.x - origin.x) / zoom) : testHoverX - pictureX;
        int py = hovered ? (int)((m.y - origin.y) / zoom) : testHoverY;
        px = SDL_clamp(px, 0, pictureW - 1);
        py = SDL_clamp(py, 0, pictureH - 1);
        int x = px + pictureX, y = py;

        {
            // the pointer is the pixel it is over: outlined, light inside dark (seen on any colour), and no arrow
            ImDrawList *over = ImGui::GetWindowDrawList();
            ImVec2 a(origin.x + px * zoom, origin.y + py * zoom), b(a.x + zoom, a.y + zoom);
            over->AddRect(ImVec2(a.x - 2, a.y - 2), ImVec2(b.x + 2, b.y + 2), IM_COL32(0, 0, 0, 255), 0.0f, 0, 2.0f);
            over->AddRect(ImVec2(a.x - 1, a.y - 1), ImVec2(b.x + 1, b.y + 1), IM_COL32(255, 255, 255, 255), 0.0f, 0, 1.0f);
            if (hovered) {
                ImGui::SetMouseCursor(ImGuiMouseCursor_None);
            }
        }
        if (ImGui::IsItemClicked()) {
            picked = true;
            pickX = x;
            pickY = y;
            Pick(frameShown);
        }
        // the magnifier: the pixels about the pointer, ten times over, the one under it outlined
        const int span = 17;
        const float cell = 10.0f * ui;
        int left = SDL_clamp(px - span / 2, 0, pictureW - span), top = SDL_clamp(py - span / 2, 0, pictureH - span);
        if (!hovered) {
            ImGui::SetNextWindowPos(ImVec2(origin.x + (px + 2) * zoom, origin.y + (py + 2) * zoom));
        }
        ImGui::BeginTooltip();
        ImVec2 corner = ImGui::GetCursorScreenPos();
        PixelImage(ImVec2(span * cell, span * cell), ImVec2((float)left / pictureW, top / (float)pictureH),
                   ImVec2((float)(left + span) / pictureW, (top + span) / (float)pictureH), cell < pictureScale);
        ImVec2 a(corner.x + (px - left) * cell, corner.y + (py - top) * cell);
        ImGui::GetWindowDrawList()->AddRect(ImVec2(a.x - 1, a.y - 1), ImVec2(a.x + cell + 1, a.y + cell + 1),
                                            IM_COL32(0, 0, 0, 255), 0.0f, 0, 3.0f);
        ImGui::GetWindowDrawList()->AddRect(a, ImVec2(a.x + cell, a.y + cell), IM_COL32(255, 0, 255, 255), 0.0f, 0, 1.5f);
        if (hasPicture) {
            // (the middle of the console pixel's picture pixels)
            const uint8_t *rgb = &picture[((size_t)(py * pictureScale + pictureScale / 2) * picturePixelsW +
                                           (size_t)(px * pictureScale + pictureScale / 2)) * 3];
            ImGui::Text("pixel %d, %d   colour %d, %d, %d", x, y, rgb[0], rgb[1], rgb[2]);
        } else {
            ImGui::Text("pixel %d, %d", x, y);
        }
        ImGui::EndTooltip();
    }
    ImDrawList *draw = ImGui::GetWindowDrawList();
    draw->PushClipRect(origin, ImVec2(origin.x + pictureW * zoom, origin.y + pictureH * zoom), true);
    if (pickHit >= 0 && pickHit < hitCount) {
        const FrameCapPrim *p = &f->prims[hits[pickHit].prim];
        int corners = p->kind == FRAMECAP_FILL ? 0 : p->count;
        // its outline: the quad's corners go 0, 1, 3, 2 around
        static const int quadOrder[4] = {0, 1, 3, 2};
        ImVec2 points[4];
        for (int i = 0; i < corners; i++) {
            const GpuVertex *v = &p->v[corners == 4 ? quadOrder[i] : i];
            points[i] = ImVec2(origin.x + (v->x - f->areaX - pictureX) * zoom, origin.y + (v->y - f->areaY) * zoom);
        }
        if (corners >= 3) {
            // just outside its edges (a primitive of a few pixels is not covered in green)
            OutsideOutline(points, corners, 2.0f);
            draw->AddPolyline(points, corners, IM_COL32(0, 0, 0, 255), ImDrawFlags_Closed, 4.0f);
            draw->AddPolyline(points, corners, IM_COL32(0, 255, 0, 255), ImDrawFlags_Closed, 2.0f);
        } else if (corners == 2) {
            draw->AddPolyline(points, corners, IM_COL32(0, 255, 0, 255), ImDrawFlags_Closed, 2.0f);
        }
    }
    if (picked) {
        // the picked pixel, outlined as the pointer is (a circle about it hid a primitive of a few pixels)
        ImVec2 a(origin.x + (pickX - pictureX) * zoom, origin.y + pickY * zoom), b(a.x + zoom, a.y + zoom);
        draw->AddRect(ImVec2(a.x - 2, a.y - 2), ImVec2(b.x + 2, b.y + 2), IM_COL32(0, 0, 0, 255), 0.0f, 0, 2.0f);
        draw->AddRect(ImVec2(a.x - 1, a.y - 1), ImVec2(b.x + 1, b.y + 1), IM_COL32(255, 0, 255, 255), 0.0f, 0, 1.0f);
    }
    draw->PopClipRect();
    ImGui::EndChild();
    if (beside) {
        ImGui::SameLine();
    } else {
        // the bar below the picture: dragged up or down, the picture's room (a double click: as the layout gives)
        float shownHeight = ImGui::GetItemRectSize().y;
        ImVec2 at = ImGui::GetCursorScreenPos();
        ImGui::InvisibleButton("##split", ImVec2(room.x, splitter));
        bool over = ImGui::IsItemHovered() || ImGui::IsItemActive();
        if (over) {
            ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeNS);
        }
        if (ImGui::IsItemActive() && ImGui::GetIO().MouseDelta.y != 0) {
            pictureRoom = shownHeight + ImGui::GetIO().MouseDelta.y;
        }
        if (over && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
            pictureRoom = 0;
        }
        ImGui::GetWindowDrawList()->AddLine(ImVec2(at.x, at.y + splitter * 0.5f), ImVec2(at.x + room.x, at.y + splitter * 0.5f),
                                            ImGui::GetColorU32(over ? ImGuiCol_SeparatorActive : ImGuiCol_Separator),
                                            over ? 3.0f : 1.0f);
    }
    ImGui::BeginChild("##pixel", ImVec2(0, 0), ImGuiChildFlags_None, ImGuiWindowFlags_HorizontalScrollbar);
    if (picked) {
        // wrapped at the pane's edge (the pane scrolls sideways for the details' long lines)
        ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x);
        ImGui::TextWrapped("Pixel %d, %d: %d primitives there (topmost first). Click one for its details.", pickX,
                           pickY, hitCount);
        ImGui::PopTextWrapPos();
    } else {
        ImGui::TextUnformatted("Click the picture to pick a pixel.");
    }
    // the list, above the picked primitive's details (eight lines)
    float listHeight = SDL_max(120 * ui, ImGui::GetContentRegionAvail().y - 8 * ImGui::GetTextLineHeightWithSpacing());
    if (ImGui::BeginTable("hits", 4, ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY | ImGuiTableFlags_Borders,
                          ImVec2(-1, listHeight))) {
        ImGui::TableSetupColumn("#", ImGuiTableColumnFlags_WidthFixed, 40 * ui);
        ImGui::TableSetupColumn("built by", ImGuiTableColumnFlags_WidthFixed, 190 * ui);
        ImGui::TableSetupColumn("writes", ImGuiTableColumnFlags_WidthFixed, 60 * ui);
        ImGui::TableSetupColumn("notes");
        ImGui::TableHeadersRow();
        for (int k = hitCount - 1; k >= 0; k--) {
            const FrameCapHit *h = &hits[k];
            const FrameCapPrim *p = &f->prims[h->prim];
            char name[48], label[96], notes[256];
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            SDL_snprintf(label, sizeof(label), "%u##hit%d", p->serial, k);
            if (ImGui::Selectable(label, pickHit == k, ImGuiSelectableFlags_SpanAllColumns)) {
                pickHit = k;
            }
            ImGui::TableNextColumn();
            ImGui::Text("%s  %s", p->tag[0] ? p->tag : "(untagged)", PrimName(p, name, sizeof(name)));
            ImGui::TableNextColumn();
            // the colour, as tall as the row's text (a swatch of its own: one per row, not a widget)
            ImVec2 at = ImGui::GetCursorScreenPos();
            float tall = ImGui::GetTextLineHeight();
            ImGui::GetWindowDrawList()->AddRectFilled(
                at, ImVec2(at.x + 40 * ui, at.y + tall),
                ImGui::GetColorU32(ImVec4(h->r / 255.0f, h->g / 255.0f, h->b / 255.0f, 1.0f)));
            ImGui::Dummy(ImVec2(40 * ui, tall));
            ImGui::TableNextColumn();
            Explain(p, h, notes, sizeof(notes));
            ImGui::TextUnformatted(notes);
        }
        ImGui::EndTable();
    }
    if (pickHit >= 0 && pickHit < hitCount) {
        const FrameCapHit *h = &hits[pickHit];
        const FrameCapPrim *p = &f->prims[h->prim];
        char name[48];
        ImGui::Text("#%u %s, %s, packet %02x at %llx, triangle %d", p->serial, PrimName(p, name, sizeof(name)),
                    p->tag[0] ? p->tag : "(untagged)", p->code, (unsigned long long)p->address, h->triangle);
        for (int i = 0; i < (p->kind == FRAMECAP_FILL ? 2 : p->count); i++) {
            const GpuVertex *v = &p->v[i];
            ImGui::Text("  corner %d: packet %d,%d  drawn %.1f,%.1f  depth %.0f  rgb %d,%d,%d  a %d  uv %.0f,%.0f", i,
                        p->ix[i], p->iy[i], v->x - f->offsetX, v->y - f->offsetY, v->w, v->r, v->g, v->b, v->a, v->u,
                        v->v);
        }
        if (p->draw.textured) {
            ImGui::Text("  texture page %d,%d (%s), palette %d,%d; at the pixel uv %.1f,%.1f texel %04x", p->draw.pageX,
                        p->draw.pageY, p->draw.depth == 0 ? "4-bit" : p->draw.depth == 1 ? "8-bit" : "15-bit",
                        p->draw.clutX, p->draw.clutY, h->u, h->v, h->texel & 0xFFFF);
        }
        ImGui::Text("  writes rgb %.0f,%.0f,%.0f", h->r, h->g, h->b);
    }
    ImGui::EndChild();
}

/* WIPEOUT_DEBUG_UI=stats|graphics|game|recorder|files (tests): the tab shown first */
static ImGuiTabItemFlags FirstTab(const char *name)
{
    static int done;
    const char *wanted = SDL_getenv("WIPEOUT_DEBUG_UI");

    if (done >= 5 || !wanted || SDL_strcasecmp(wanted, name)) {
        return 0;
    }
    done++;
    return ImGuiTabItemFlags_SetSelected;
}

/* The console's size follows the game window's: laid out for 720 points across, it is scaled to fit the window
   (ImGui works in the window's points; the backend draws them at the display's density). */
static void FitToWindow(void)
{
    static float applied;
    int w, h;
    float ui;

    SDL_GetWindowSize(window, &w, &h);
    if (w <= 0 || h <= 0) {
        return;
    }
#ifdef PORT_MOBILE
    /* a phone: never smaller than the screen's own scale (Android sizes its window in pixels), and it scrolls */
    ui = SDL_max(SDL_min(w * 0.92f / 720.0f, h * 0.9f / 560.0f), SDL_GetDisplayContentScale(SDL_GetDisplayForWindow(window)));
    ui = SDL_clamp(ui, 1.0f, 6.0f);
#else
    ui = SDL_clamp(SDL_min(w * 0.92f / 720.0f, h * 0.9f / 560.0f), 0.6f, 3.0f);
#endif
    if (SDL_fabsf(ui - applied) < 0.01f) {
        return;
    }
    applied = ui;
    ImGui::GetStyle() = baseStyle;
    ImGui::GetStyle().ScaleAllSizes(ui);
    ImGui::GetIO().FontGlobalScale = ui;
}

// ---- choosing files: the system's file dialog, or where the system has none the console's own browser ----

struct Picker {
    char *chosen;     // the answer, until taken
    bool folder;      // a folder is wanted, else a file of the kind:
    int kind;         // PICK_*
    bool browse;      // the system had no dialog: the console's browser
    char start[1024]; // the folder it starts in
};
enum { PICK_DISC, PICK_ZIP, PICK_N64, PICK_CARD }; // a disc image (.cue), a texture pack (.zip), a cartridge
                                                    // image, a memory card or save
static Picker discPicker, originalPicker, packPicker = {nullptr, false, PICK_ZIP, false, ""},
    n64Picker = {nullptr, false, PICK_N64, false, ""}, musicPicker, cardPicker = {nullptr, false, PICK_CARD, false, ""};
static Picker *browsing;            // the picker the console's browser is open for
static char browseDir[1024];
static char **browseNames;          // its entries: disc images first, then folders (with a trailing /)
static int browseCount;

static void SDLCALL PickerAnswer(void *user, const char *const *files, int filter)
{
    Picker *picker = (Picker *)user;

    (void)filter;
    SDL_LockMutex(pickLock);
    if (!files) {
        picker->browse = true; // no dialog on this system (or it failed): the console's browser instead
    } else if (files[0]) {
        SDL_free(picker->chosen);
        picker->chosen = SDL_strdup(files[0]);
    }
    SDL_UnlockMutex(pickLock);
}

// The folder of a path (the path itself when it is a folder), for where a picker starts.
static void StartFolder(const char *path, char *out, size_t size)
{
    SDL_PathInfo info;

    if (path && path[0] && SDL_GetPathInfo(path, &info)) {
        SDL_strlcpy(out, path, size);
        if (info.type != SDL_PATHTYPE_DIRECTORY) {
            char *slash = SDL_strrchr(out, '/');
#ifdef _WIN32
            char *back = SDL_strrchr(out, '\\');
            if (back && (!slash || back > slash)) {
                slash = back;
            }
#endif
            if (slash) {
                slash[1] = 0;
            }
        }
        return;
    }
    const char *home = PortImportFolder() ? PortImportFolder() : SDL_GetUserFolder(SDL_FOLDER_HOME);
    SDL_strlcpy(out, home ? home : "/", size);
}

static void PickerOpen(Picker *picker, bool folder, const char *current)
{
    static const SDL_DialogFileFilter cue[] = {
        {"PlayStation disc image (.cue, .bin, or an archive of one)", PORT_DISC_EXTENSIONS}};
    static const SDL_DialogFileFilter zip[] = {{"Texture pack (.zip)", "zip"}};
    static const SDL_DialogFileFilter n64[] = {{"Nintendo 64 cartridge image (.z64, .n64, .v64)", "z64;n64;v64"}};
    static const SDL_DialogFileFilter card[] = {
        {"Memory card or save", "mcd;mcr;srm;mc;gme;mem;vgs;vmp;mcs;mcb;psx;ddf;vm1;ps;bin;sav;card"}, {"All files", "*"}};

    picker->folder = folder;
    StartFolder(current, picker->start, sizeof(picker->start));
#if defined(__EMSCRIPTEN__) || defined(SDL_PLATFORM_IOS) /* (no file dialog: the console's own browser) */
    (void)cue;
    (void)zip;
    (void)n64;
    (void)card;
    picker->browse = true;
#else
    if (SDL_getenv("WIPEOUT_CONSOLE_BROWSER")) {
        picker->browse = true; /* the console's browser, not the system's dialog */
        return;
    }
    if (folder) {
        SDL_ShowOpenFolderDialog(PickerAnswer, picker, window, picker->start, false);
    } else {
        if (picker->kind == PICK_CARD) {
            SDL_ShowOpenFileDialog(PickerAnswer, picker, window, card, 2, picker->start, false);
        } else {
            SDL_ShowOpenFileDialog(PickerAnswer, picker, window,
                                   picker->kind == PICK_ZIP ? zip : picker->kind == PICK_N64 ? n64 : cue, 1,
                                   picker->start, false);
        }
    }
#endif
}

// The picker's answer, once (SDL_free it), or nullptr.
static char *PickerTake(Picker *picker)
{
    char *chosen;

    SDL_LockMutex(pickLock);
    chosen = picker->chosen;
    picker->chosen = nullptr;
    if (picker->browse && !browsing) {
        picker->browse = false;
        browsing = picker;
        browseDir[0] = 0;
    }
    SDL_UnlockMutex(pickLock);
    return chosen;
}

static int CompareNames(const void *a, const void *b)
{
    const char *x = *(const char *const *)a, *y = *(const char *const *)b;
    bool xd = x[strlen(x) - 1] == '/', yd = y[strlen(y) - 1] == '/';

    return xd != yd ? (xd ? 1 : -1) : SDL_strcasecmp(x, y); /* the disc images first, then the folders */
}

// Whether a file's name is of the kind a picker wants.
static bool Wanted(int kind, const char *name)
{
    size_t length = strlen(name);
    const char *extension = length > 4 ? name + length - 4 : name;

    switch (kind) {
    case PICK_ZIP:
        return !SDL_strcasecmp(extension, ".zip");
    case PICK_N64:
        return !SDL_strcasecmp(extension, ".z64") || !SDL_strcasecmp(extension, ".n64") ||
               !SDL_strcasecmp(extension, ".v64");
    case PICK_CARD:
        return true;
    default:
        return PortIsDiscName(name);
    }
}

// One entry of the folder (not what is inside its folders): folders, and disc images unless a folder is wanted.
static SDL_EnumerationResult SDLCALL BrowseEntry(void *user, const char *dir, const char *name)
{
    static int capacity;
    char path[2048], named[1100];
    SDL_PathInfo info;
    size_t length = strlen(name);

    (void)user;
    if (name[0] == '.') {
        return SDL_ENUM_CONTINUE;
    }
    SDL_snprintf(path, sizeof(path), "%s%s", dir, name);
    if (!SDL_GetPathInfo(path, &info)) {
        return SDL_ENUM_CONTINUE;
    }
    if (info.type == SDL_PATHTYPE_DIRECTORY) {
        SDL_snprintf(named, sizeof(named), "%s/", name);
    } else if (!browsing->folder && Wanted(browsing->kind, name)) {
        SDL_strlcpy(named, name, sizeof(named));
    } else {
        return SDL_ENUM_CONTINUE;
    }
    if (browseCount == capacity || !browseNames) {
        capacity = capacity ? capacity * 2 : 64;
        browseNames = (char **)SDL_realloc(browseNames, (size_t)capacity * sizeof(char *));
    }
    browseNames[browseCount++] = SDL_strdup(named);
    return SDL_ENUM_CONTINUE;
}

static void BrowseRead(const char *dir)
{
    int i;

    for (i = 0; i < browseCount; i++) {
        SDL_free(browseNames[i]);
    }
    browseCount = 0;
    SDL_strlcpy(browseDir, dir, sizeof(browseDir));
    SDL_EnumerateDirectory(dir, BrowseEntry, nullptr);
    if (browseCount) {
        SDL_qsort(browseNames, (size_t)browseCount, sizeof(char *), CompareNames);
    }
}

// The console's own browser: folders to go into, and the disc images (or, for a folder, "Choose this folder").
static void Browser(void)
{
    char path[2048];
    int i;

    if (!browsing) {
        return;
    }
    if (!browseDir[0]) {
        SDL_strlcpy(path, browsing->start, sizeof(path));
        size_t length = strlen(path);
        while (length > 1 && (path[length - 1] == '/' || path[length - 1] == '\\')) {
            path[--length] = 0;
        }
        BrowseRead(path);
        ImGui::OpenPopup("Choose a file");
    }
    ImGui::SetNextWindowSize(ImVec2(ImGui::GetMainViewport()->WorkSize.x * 0.8f,
                                    ImGui::GetMainViewport()->WorkSize.y * 0.8f), ImGuiCond_Appearing);
    if (!ImGui::BeginPopupModal("Choose a file", nullptr, ImGuiWindowFlags_NoSavedSettings)) {
        browsing = nullptr;
        return;
    }
    ImGui::TextWrapped("%s", browseDir);
    if (ImGui::Button("Up")) {
        SDL_strlcpy(path, browseDir, sizeof(path));
        char *slash = SDL_strrchr(path, '/');
        if (slash && slash != path) {
            *slash = 0;
        } else {
            SDL_strlcpy(path, "/", sizeof(path));
        }
        BrowseRead(path);
    }
    if (browsing->folder) {
        ImGui::SameLine();
        if (ImGui::Button("Choose this folder")) {
            SDL_LockMutex(pickLock);
            browsing->chosen = SDL_strdup(browseDir);
            SDL_UnlockMutex(pickLock);
            browsing = nullptr;
            ImGui::CloseCurrentPopup();
        }
    }
    ImGui::SameLine();
    if (ImGui::Button("Cancel")) {
        browsing = nullptr;
        ImGui::CloseCurrentPopup();
    }
    ImGui::BeginChild("##entries", ImVec2(0, 0), ImGuiChildFlags_Borders);
    for (i = 0; browsing && i < browseCount; i++) {
        const char *name = browseNames[i];
        bool folder = name[strlen(name) - 1] == '/';

        if (ImGui::Selectable(name)) {
            SDL_snprintf(path, sizeof(path), "%s%s%s", browseDir, strcmp(browseDir, "/") ? "/" : "", name);
            if (folder) {
                path[strlen(path) - 1] = 0;
                BrowseRead(path);
                break;
            }
            SDL_LockMutex(pickLock);
            browsing->chosen = SDL_strdup(path);
            SDL_UnlockMutex(pickLock);
            browsing = nullptr;
            ImGui::CloseCurrentPopup();
        }
    }
    ImGui::EndChild();
    ImGui::EndPopup();
}

// ---- touch controls (touch.cpp) ----

// Help text in the disabled colour, wrapped to the window.
static void DisabledWrapped(const char *text)
{
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyle().Colors[ImGuiCol_TextDisabled]);
    ImGui::TextWrapped("%s", text);
    ImGui::PopStyleColor();
}

static void TouchControls(void)
{
    static const char *const modes[] = {"Automatic", "On", "Off"};
    int mode = SDL_clamp(portSettings.touchControls, 0, 2);
    int size = portSettings.touchSize > 0 ? portSettings.touchSize : 100;
    int opacity = portSettings.touchOpacity > 0 ? portSettings.touchOpacity : 60;

    ImGui::TextUnformatted("Touch controls");
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 10);
    if (ImGui::Combo("##touch", &mode, modes, IM_ARRAYSIZE(modes))) {
        portSettings.touchControls = mode;
        Changed();
    }
#ifdef PORT_MOBILE
    DisabledWrapped("Automatic: shown until a gamepad or keyboard is used, and again at the next touch.");
#else
    DisabledWrapped("Automatic: shown once the screen is touched, until a key or gamepad is used. While they are "
                        "shown the mouse works them too.");
#endif
    DisabledWrapped("Left: a stick wherever the thumb lands (steering, the menus' cursor). Right: thrust, fire, the "
                        "air brakes, drop and view in a race, the four buttons in the menus. Top: pause, and this console.");
    ImGui::BeginDisabled(mode == TOUCH_OFF);
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 14);
    if (ImGui::SliderInt("Size##touch", &size, 50, 200, "%d%%")) {
        portSettings.touchSize = size;
    }
    if (ImGui::IsItemDeactivatedAfterEdit()) {
        Changed();
    }
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 14);
    if (ImGui::SliderInt("Opacity##touch", &opacity, 10, 100, "%d%%")) {
        portSettings.touchOpacity = opacity;
    }
    if (ImGui::IsItemDeactivatedAfterEdit()) {
        Changed();
    }
    ImGui::EndDisabled();
}

// ---- the Wipeout XL disc ----

// Whether a disc image is Wipeout XL's (USA) or WipEout 2097's (Europe, the same game, region.c): its program and
// data folder; message says what is wrong.
static bool CheckDisc(const char *path, char *message, size_t size)
{
    char error[256];
    int32_t lba;
    uint32_t length;
    Disc *disc = DiscOpen(path, error, sizeof(error));

    if (!disc) {
        SDL_snprintf(message, size, "%s", error);
        return false;
    }
    bool ok = ((DiscFindFile(disc, "\\SCUS_943.51", &lba, &length) || DiscFindFile(disc, "\\SLES_003.27", &lba, &length) ||
                DiscFindFile(disc, "\\SIPS_600.10", &lba, &length)) &&
               DiscFindFile(disc, "\\WIPEOUT2\\TEXTURES\\MENUTIMS.CMP", &lba, &length)) ||
              PortSaturnDiscIs(disc) || // (the Sega Saturn's: saturn.c)
              PortPcDiscIs(disc);       // (the PC CD-ROM version's: pc.c)
    DiscClose(disc);
    if (!ok) {
        SDL_snprintf(message, size, "That is not Wipeout XL (USA, Japan) or WipEout 2097 (Europe) for the PlayStation (its "
                                    "program, SCUS_943.51, SIPS_600.10 or SLES_003.27, and WIPEOUT2 folder), nor the Sega Saturn's or the PC CD-ROM version's.");
    }
    return ok;
}

// An archive of a disc image: unpacked on a thread of its own (discimage.c), then used as a disc (for Wipeout XL
// or the original Wipeout, unpackFor).
static SDL_Thread *unpacking;
static SDL_AtomicInt unpacked; // 1 done, 2 failed
static char unpackArchive[1024], unpackCue[1200], unpackMessage[300];
enum { UNPACK_XL, UNPACK_ORIGINAL };
static int unpackFor;

static int SDLCALL Unpack(void *)
{
    char local[1024];

    // (Android's picker: a document, copied into the game's folder first; the copy is the disc from then on)
    if (!PortImportFile(unpackArchive, local, sizeof(local), unpackMessage, sizeof(unpackMessage))) {
        SDL_SetAtomicInt(&unpacked, 2);
        return 0;
    }
    SDL_strlcpy(unpackArchive, local, sizeof(unpackArchive));
    SDL_SetAtomicInt(&unpacked, PortDiscImage(unpackArchive, unpackCue, sizeof(unpackCue), unpackMessage,
                                              sizeof(unpackMessage)) ? 1 : 2);
    return 0;
}

// Starts unpacking an archive (unless one is being unpacked); whether it is one.
static bool StartUnpack(const char *path, int what, char *message)
{
    if (!PortIsArchive(path) && SDL_strncmp(path, "content://", 10)) {
        return false;
    }
    if (!unpacking) {
        SDL_strlcpy(unpackArchive, path, sizeof(unpackArchive));
        unpackFor = what;
        SDL_SetAtomicInt(&unpacked, 0);
        unpacking = SDL_CreateThread(Unpack, "unpack", nullptr);
        message[0] = 0;
    }
    return true;
}

static void UseDisc(const char *path)
{
    char cue[1200];

    SDL_strlcpy(discEdit, path, sizeof(discEdit));
    if (PortPcFolderIs(path)) {
        // the PC CD-ROM version's files in a folder (pc.c): used as they are
        SDL_strlcpy(portSettings.discPath, path, sizeof(portSettings.discPath));
        Changed();
        discMessage[0] = 0;
        return;
    }
    if (StartUnpack(path, UNPACK_XL, discMessage)) {
        return;
    }
    if (PortDiscImage(path, cue, sizeof(cue), discMessage, sizeof(discMessage)) &&
        CheckDisc(cue, discMessage, sizeof(discMessage))) {
        SDL_strlcpy(portSettings.discPath, path, sizeof(portSettings.discPath));
        Changed();
        discMessage[0] = 0;
    }
}

static void OpenOriginal(const char *path);

// The unpacking's end: the archive is the disc from then on (its image is used as unpacked).
static void Unpacked(void)
{
    int state = SDL_GetAtomicInt(&unpacked);

    if (!unpacking || !state) {
        return;
    }
    SDL_WaitThread(unpacking, nullptr);
    unpacking = nullptr;
    if (unpackFor == UNPACK_ORIGINAL) {
        if (state == 2) {
            SDL_strlcpy(originalMessage, unpackMessage, sizeof(originalMessage));
        } else {
            OpenOriginal(unpackArchive); /* (unpacked now: at once) */
        }
    } else if (state == 2) {
        SDL_strlcpy(discMessage, unpackMessage, sizeof(discMessage));
    } else if (CheckDisc(unpackCue, discMessage, sizeof(discMessage))) {
        SDL_strlcpy(portSettings.discPath, unpackArchive, sizeof(portSettings.discPath));
        Changed();
        discMessage[0] = 0;
    }
}

// The unpacking's progress, when it is for this (UNPACK_*).
static void UnpackProgress(int what)
{
    if (unpacking && unpackFor == what) {
        char label[64];
        SDL_snprintf(label, sizeof(label), "Unpacking %d%%", PortArchiveProgress() / 10);
        ImGui::ProgressBar(PortArchiveProgress() / 1000.0f, ImVec2(-1, 0), label);
    }
}

static void XlDisc(void)
{
    static bool tested;
    char *chosen;

    if (!tested && SDL_getenv("WIPEOUT_TEST_BROWSE")) {
        PickerOpen(&discPicker, false, discEdit); /* tests: the picker, at once */
    }
    if (!tested && SDL_getenv("WIPEOUT_TEST_RESTART")) {
        /* tests: this disc, and the game again with it */
        char path[1024];

        SDL_strlcpy(path, SDL_getenv("WIPEOUT_TEST_RESTART"), sizeof(path));
        SDL_UnsetEnvironmentVariable(SDL_GetEnvironment(), "WIPEOUT_TEST_RESTART");
        UseDisc(path);
        PortRestart(path);
    }
    if (!tested && SDL_getenv("WIPEOUT_TEST_USE_DISC")) {
        UseDisc(SDL_getenv("WIPEOUT_TEST_USE_DISC")); /* tests: this disc, as if chosen */
    }
    tested = true;
    Unpacked();
    chosen = PickerTake(&discPicker);

    if (chosen) {
        UseDisc(chosen);
        SDL_free(chosen);
    }
    ImGui::TextUnformatted("Wipeout XL disc image");
    ImGui::TextWrapped("Wipeout XL (USA) or WipEout 2097 (Europe) for the PlayStation, or Wipeout XL (Japan) or WipEout "
                       "2097 (Europe) for the Sega Saturn or the PC CD-ROM: a .cue, a .bin, an .iso, or an archive of "
                       "them; the PC CD-ROM's files may be a folder too.");
    ImGui::TextColored(ImVec4(0.5f, 1.0f, 0.5f, 1.0f), "In use: %s",
                       PortSaturnDisc() ? PortSaturnTitle()
                       : PortPcData()   ? PortPcTitle()
                       : PortRegionEurope() ? "WipEout 2097 (Europe)" : "Wipeout XL (USA)");
    UnpackProgress(UNPACK_XL);
    if (ImGui::Button("Browse...##disc")) {
        PickerOpen(&discPicker, false, discEdit);
    }
    ImGui::SameLine();
    if (ImGui::Button("... or a folder##disc")) {
        PickerOpen(&discPicker, true, discEdit); // (the PC CD-ROM's files copied)
    }
    ImGui::SameLine();
    ImGui::SetNextItemWidth(-ImGui::CalcTextSize("Use this").x - ImGui::GetStyle().ItemSpacing.x -
                            ImGui::GetStyle().FramePadding.x * 2);
    ImGui::InputText("##disc", discEdit, sizeof(discEdit));
    ImGui::SameLine();
    if (ImGui::Button("Use this##disc")) {
        UseDisc(discEdit);
    }
    if (discMessage[0]) {
        TextWrappedColored(ImVec4(1.0f, 0.5f, 0.4f, 1.0f), "%s", discMessage);
    }
    if (portSettings.discPath[0] && portConfig.discGiven && strcmp(portSettings.discPath, portConfig.discGiven) != 0) {
        TextWrappedColored(ImVec4(1.0f, 0.8f, 0.3f, 1.0f), "The game starts with %s from now on.",
                           portSettings.discPath);
#ifdef PORT_MOBILE
        ImGui::TextWrapped("Close the game and open it again to play it."); /* (an app cannot start itself again) */
#else
        if (ImGui::Button("Restart with it now")) {
            if (!PortRestart(portSettings.discPath)) {
                SDL_snprintf(discMessage, sizeof(discMessage), "The game could not be started again: %s", SDL_GetError());
            }
        }
#endif
    }
}

// The original Wipeout's tracks (platform/original.c): the player's copy of the original, raced from the RACING
// CLASS menu's WIPEOUT line.

static void OpenOriginal(const char *path)
{
    if (PortOriginalOpen(path, originalMessage, sizeof(originalMessage)) > 0 || !path[0]) {
        SDL_strlcpy(portSettings.originalPath, path, sizeof(portSettings.originalPath));
        Changed();
    }
}

static void UseOriginal(const char *path)
{
    SDL_strlcpy(originalEdit, path, sizeof(originalEdit));
    if (!StartUnpack(path, UNPACK_ORIGINAL, originalMessage)) {
        OpenOriginal(path);
    }
}

static void OriginalWipeout(void)
{
    char *chosen;

    Unpacked();
    chosen = PickerTake(&originalPicker);

    if (chosen) {
        UseOriginal(chosen);
        SDL_free(chosen);
    }
    ImGui::TextUnformatted("The original Wipeout (PlayStation)");
    ImGui::TextWrapped("Its disc image or its WIPEOUT data folder. Its tracks are on the RACING CLASS menu's WIPEOUT line.");
    int tracks = PortOriginalFoundCount();
    if (!originalEdit[0] && PortOriginalSource()[0]) {
        SDL_strlcpy(originalEdit, PortOriginalSource(), sizeof(originalEdit));
    }
    if (tracks >= 14) {
        ImGui::TextColored(ImVec4(0.5f, 1.0f, 0.5f, 1.0f), "%d tracks", tracks);
    } else if (tracks > 0) {
        ImGui::TextColored(ImVec4(0.5f, 1.0f, 0.5f, 1.0f), "%d of the original's 14 tracks", tracks);
    } else {
        ImGui::TextDisabled("None chosen.");
    }
    if (originalMessage[0] && tracks == 0) {
        ImGui::TextWrapped("%s", originalMessage); /* (why nothing was found) */
    }
    UnpackProgress(UNPACK_ORIGINAL);
#ifndef __EMSCRIPTEN__
    if (ImGui::Button("Browse for its disc image...")) {
        PickerOpen(&originalPicker, false, originalEdit);
    }
    ImGui::SameLine();
    if (ImGui::Button("... or its data folder")) {
        PickerOpen(&originalPicker, true, originalEdit);
    }
    ImGui::SameLine();
#endif
    if (ImGui::Button("Forget it")) {
        UseOriginal("");
        originalMessage[0] = 0;
    }
    ImGui::SetNextItemWidth(-ImGui::CalcTextSize("Use this").x - ImGui::GetStyle().ItemSpacing.x -
                            ImGui::GetStyle().FramePadding.x * 2);
    ImGui::InputText("##original", originalEdit, sizeof(originalEdit));
    ImGui::SameLine();
    if (ImGui::Button("Use this")) {
        UseOriginal(originalEdit);
    }
}

// Wipeout 64's tracks (platform/original.c): the player's cartridge image, its tracks on the same WIPEOUT line.

static void UseWipeout64(const char *path)
{
    SDL_strlcpy(n64Edit, path, sizeof(n64Edit));
    if (PortWipeout64Open(path, n64Message, sizeof(n64Message)) > 0 || !path[0]) {
        SDL_strlcpy(portSettings.wipeout64Path, path, sizeof(portSettings.wipeout64Path));
        Changed();
    }
}

static void Wipeout64(void)
{
    char *chosen = PickerTake(&n64Picker);

    if (chosen) {
        UseWipeout64(chosen);
        SDL_free(chosen);
    }
    ImGui::TextUnformatted("Wipeout 64 (Nintendo 64)");
    ImGui::TextWrapped("Its cartridge image (.z64, .n64 or .v64). Its tracks are on the WIPEOUT line too, at Rapier class.");
    int tracks = PortWipeout64TrackCount();
    if (!n64Edit[0] && PortWipeout64Source()[0]) {
        SDL_strlcpy(n64Edit, PortWipeout64Source(), sizeof(n64Edit));
    }
    if (tracks > 0) {
        ImGui::TextColored(ImVec4(0.5f, 1.0f, 0.5f, 1.0f), "%d tracks", tracks);
    } else {
        ImGui::TextDisabled("None chosen.");
    }
    if (n64Message[0] && tracks == 0) {
        ImGui::TextWrapped("%s", n64Message);
    }
#ifndef __EMSCRIPTEN__
    if (ImGui::Button("Browse for its cartridge image...")) {
        PickerOpen(&n64Picker, false, n64Edit);
    }
    ImGui::SameLine();
#endif
    if (ImGui::Button("Forget it##n64")) {
        UseWipeout64("");
        n64Message[0] = 0;
    }
    ImGui::SetNextItemWidth(-ImGui::CalcTextSize("Use this").x - ImGui::GetStyle().ItemSpacing.x -
                            ImGui::GetStyle().FramePadding.x * 2);
    ImGui::InputText("##n64", n64Edit, sizeof(n64Edit));
    ImGui::SameLine();
    if (ImGui::Button("Use this##n64")) {
        UseWipeout64(n64Edit);
    }
}

// Music (music.c): the player's own folder of music in place of the disc's soundtrack.

static void UseMusic(const char *path)
{
    SDL_strlcpy(musicEdit, path, sizeof(musicEdit));
    if (PortMusicOpen(path, musicMessage, sizeof(musicMessage)) > 0 || !path[0]) {
        SDL_strlcpy(portSettings.musicFolder, path, sizeof(portSettings.musicFolder));
        if (path[0]) {
            portSettings.customMusic = 1;
        }
        Changed();
        PortMusicSettingsChanged();
    }
}

static void Music(void)
{
    char *chosen = PickerTake(&musicPicker);

    if (chosen) {
        UseMusic(chosen);
        SDL_free(chosen);
    }
    if (!musicEdit[0] && PortMusicFolder()[0]) {
        SDL_strlcpy(musicEdit, PortMusicFolder(), sizeof(musicEdit));
    }
    ImGui::TextUnformatted("Music");
    bool own = portSettings.customMusic != 0;
    if (ImGui::Checkbox("Play my own music instead of the game's", &own)) {
        portSettings.customMusic = own;
        Changed();
        PortMusicSettingsChanged();
    }
    ImGui::SameLine();
    bool shuffle = portSettings.musicShuffle != 0;
    if (ImGui::Checkbox("Shuffle", &shuffle)) {
        portSettings.musicShuffle = shuffle;
        Changed();
        PortMusicSettingsChanged();
    }
    ImGui::TextWrapped("A folder of MP3, FLAC, Ogg Vorbis or WAV files, played in place of the game's music.");
    if (PortMusicCount() > 0) {
        ImGui::TextColored(ImVec4(0.5f, 1.0f, 0.5f, 1.0f), "%d songs", PortMusicCount());
        const char *playing = PortMusicPlaying();
        if (playing[0]) {
            ImGui::Text("Playing: %s", playing);
            ImGui::SameLine();
            if (ImGui::SmallButton("Next song")) {
                PortMusicSkip();
            }
        }
    } else {
        ImGui::TextDisabled("No folder chosen.");
    }
    if (musicMessage[0] && PortMusicCount() == 0) {
        TextWrappedColored(ImVec4(1.0f, 0.5f, 0.4f, 1.0f), "%s", musicMessage);
    }
#ifndef __EMSCRIPTEN__
    if (ImGui::Button("Choose the music folder...")) {
        PickerOpen(&musicPicker, true, musicEdit);
    }
    ImGui::SameLine();
#endif
    if (ImGui::Button("Forget it##music")) {
        UseMusic("");
        musicMessage[0] = 0;
    }
    ImGui::SetNextItemWidth(-ImGui::CalcTextSize("Use this").x - ImGui::GetStyle().ItemSpacing.x -
                            ImGui::GetStyle().FramePadding.x * 2);
    ImGui::InputText("##music", musicEdit, sizeof(musicEdit));
    ImGui::SameLine();
    if (ImGui::Button("Use this##music")) {
        UseMusic(musicEdit);
    }
}

// Saves (saves.c, game/src/portsave.c): the save in use, the game's cards, and other emulators' saves to import.

static void SavesTab(void)
{
    static bool scanned;
    static char message[300];
    static char extra[1024];
    char *chosen = PickerTake(&cardPicker);

    if (chosen) {
        SDL_strlcpy(extra, chosen, sizeof(extra));
        SDL_free(chosen);
        scanned = false;
    }
    if (!scanned) {
        if (!extra[0] && SDL_getenv("WIPEOUT_SAVES_FROM")) {
            SDL_strlcpy(extra, SDL_getenv("WIPEOUT_SAVES_FROM"), sizeof(extra)); /* (tests: a folder of cards) */
        }
        PortSavesScan(extra);
        scanned = true;
        if (SDL_getenv("WIPEOUT_TEST_IMPORT")) {
            /* tests: the found save of that name, imported at once */
            for (int i = 0; i < PortSavesCount(); i++) {
                if (!strcmp(PortSavesFound()[i].name, SDL_getenv("WIPEOUT_TEST_IMPORT"))) {
                    PortSavesImport(i, message, sizeof(message));
                    break;
                }
            }
            SDL_UnsetEnvironmentVariable(SDL_GetEnvironment(), "WIPEOUT_TEST_IMPORT");
        }
    }
    bool autosave = !portSettings.noAutoSave;
    if (ImGui::Checkbox("The game saves itself", &autosave)) {
        portSettings.noAutoSave = !autosave;
        Changed();
    }
    ImGui::TextWrapped("The game's LOAD/SAVE screen chooses the save in use: load one, or save under a new name.");
    if (portSettings.saveSlot[0]) {
        ImGui::Text("In use: %.8s on memory card %c", portSettings.saveSlot + 2, portSettings.saveSlot[0] == '0' ? '1' : '2');
    } else {
        ImGui::TextDisabled("No save in use yet.");
    }
    uint64_t when;
    int last = PortSavesLastWrite(&when);
    if (last) {
        ImGui::SameLine();
        if (last > 0) {
            ImGui::TextDisabled("  (saved %llu s ago)", (unsigned long long)((SDL_GetTicks() - when) / 1000));
        } else {
            ImGui::TextColored(ImVec4(1.0f, 0.5f, 0.4f, 1.0f), "  (could not save: is the memory card full?)");
        }
    }
    ImGui::Separator();
    // the game's own cards
    for (int port = 0; port < 2; port++) {
        char names[15][21];
        int sizes[15], count = PsxCardList(port, names, sizes), shown = 0;

        ImGui::Text("Memory card %d", port + 1);
        for (int i = 0; i < count; i++) {
            if (strncmp(names[i], portEuropeCard ? "BESLES-00327" : "BASCUS-94351", 12)) { // (the game's saves: card.h)
                continue;
            }
            const char *name = names[i] + 12;
            bool inUse = portSettings.saveSlot[0] == '0' + port && !strncmp(portSettings.saveSlot + 2, name, 8);
            ImGui::BulletText("%s%s", name, inUse ? "  (in use)" : "");
            if (!inUse) {
                char label[48];
                ImGui::SameLine();
                SDL_snprintf(label, sizeof(label), "Use this one##%d%d", port, i);
                if (ImGui::SmallButton(label)) {
                    PortSavesUse(port, name);
                    SDL_snprintf(message, sizeof(message), "%s: the game loads it (in the menus).", name);
                }
            }
            shown++;
        }
        if (!shown) {
            ImGui::TextDisabled("   no saves of Wipeout XL");
        }
    }
    ImGui::Separator();
    // other emulators'
    ImGui::TextUnformatted("Saves in other emulators");
    ImGui::TextWrapped("Import copies a save onto memory card 1 and loads it.");
    if (ImGui::Button("Look again")) {
        scanned = false;
    }
#ifndef __EMSCRIPTEN__
    ImGui::SameLine();
    if (ImGui::Button("Choose a memory card or save file...")) {
        PickerOpen(&cardPicker, false, extra);
    }
#endif
    if (message[0]) {
        ImGui::TextWrapped("%s", message);
    }
    const FoundSave *saves = PortSavesFound();
    int count = PortSavesCount();
    if (!count) {
        ImGui::TextDisabled("None found.");
    } else if (ImGui::BeginTable("found", 4, ImGuiTableFlags_RowBg | ImGuiTableFlags_Borders | ImGuiTableFlags_ScrollY,
                                 ImVec2(-1, 260 * ImGui::GetIO().FontGlobalScale))) {
        ImGui::TableSetupColumn("save", ImGuiTableColumnFlags_WidthFixed, 160 * ImGui::GetIO().FontGlobalScale);
        ImGui::TableSetupColumn("from", ImGuiTableColumnFlags_WidthFixed, 200 * ImGui::GetIO().FontGlobalScale);
        ImGui::TableSetupColumn("file");
        ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthFixed, 80 * ImGui::GetIO().FontGlobalScale);
        ImGui::TableHeadersRow();
        for (int i = 0; i < count; i++) {
            const FoundSave *s = &saves[i];
            char label[32];

            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::Text("%s (%s)", s->name, s->region);
            ImGui::TableNextColumn();
            ImGui::Text("%s, %s", s->program, s->format);
            ImGui::TableNextColumn();
            ImGui::TextWrapped("%s", s->file);
            ImGui::TableNextColumn();
            SDL_snprintf(label, sizeof(label), "Import##%d", i);
            if (ImGui::SmallButton(label)) {
                PortSavesImport(i, message, sizeof(message));
            }
        }
        ImGui::EndTable();
    }
}

// The resolution: the framebuffer's scale (gpu_gl.c), the window's or the player's.
// The video standard (region.c): the disc's, or either for both; the game runs to it from its start.
static void VideoStandard(void)
{
    static char standardMessage[256];
    const char *const standards[] = {PortRegionEurope() ? "By the disc (PAL)" : "By the disc (NTSC)",
                                     "NTSC (60 Hz)", "PAL (50 Hz)"};
    int standard = portSettings.videoStandard;
    if (ImGui::Combo("Video standard", &standard, standards, IM_ARRAYSIZE(standards))) {
        portSettings.videoStandard = standard;
        Changed();
    }
    bool wanted = portSettings.videoStandard == VIDEO_PAL ||
                  (portSettings.videoStandard == VIDEO_BY_DISC && PortRegionEurope());
    if (wanted != (portPal != 0)) {
#if defined(PORT_MOBILE)
        ImGui::TextDisabled("From the game's next start.");
#elif defined(__EMSCRIPTEN__)
        ImGui::TextDisabled("Reload the page to use it.");
#else
        const char *disc = portConfig.discGiven ? portConfig.discGiven : portSettings.discPath;
        if (ImGui::Button("Restart to use it") && !PortRestart(disc)) {
            SDL_snprintf(standardMessage, sizeof(standardMessage), "The game could not be started again: %s", SDL_GetError());
        }
#endif
    }
    if (standardMessage[0]) {
        TextWrappedColored(ImVec4(1.0f, 0.5f, 0.4f, 1.0f), "%s", standardMessage);
    }
}

static void Resolution(void)
{
    char auto_[64], labels[16][48];
    const char *items[17];
    int count = GpuMaxScale(), choice = SDL_min(portSettings.renderScale, count), i, w = 0, h = 0, columns = 320;

    // the console's 240 lines (PAL 256), and its 320 columns or, with widescreen, as many as the window's shape gives
    PortDrawableSize(&w, &h);
    if (portSettings.widescreen && h > 0) {
        columns = SDL_clamp((int)SDL_ceil(240.0 * w / h), 320, 320 + 2 * 400);
    }
    SDL_snprintf(auto_, sizeof(auto_), "Auto (%dx%d)", columns * GpuWindowScale(), GPU_LINES * GpuWindowScale());
    items[0] = auto_;
    for (i = 1; i <= count && i <= 16; i++) {
        SDL_snprintf(labels[i - 1], sizeof(labels[i - 1]), "%dx%d%s", columns * i, GPU_LINES * i,
                     i == 1 ? " (PS1 original resolution)" : "");
        items[i] = labels[i - 1];
    }
    if (ImGui::Combo("Resolution", &choice, items, SDL_min(count, 16) + 1)) {
        portSettings.renderScale = choice;
        Changed();
    }
    items[0] = "Off";
    int rendering = GpuScale();
    int downsample = PortDownsampleTarget(rendering, portSettings.downsample, portSettings.downsampleStyle);
    if (ImGui::BeginCombo("Downsample to", items[downsample])) {
        for (int target = 0; target <= SDL_min(rendering, 16); target++) {
            if (target && portSettings.downsampleStyle == DOWNSAMPLE_BOX && rendering % target) continue;
            if (ImGui::Selectable(items[target], downsample == target)) {
                portSettings.downsample = target;
                Changed();
            }
        }
        ImGui::EndCombo();
    }
    static const char *styles[] = {"Box", "Adaptive"};
    int style = portSettings.downsampleStyle;
    if (ImGui::Combo("Downsampling style", &style, styles, 2)) {
        portSettings.downsampleStyle = style;
        Changed();
    }
    if (style == DOWNSAMPLE_ADAPTIVE) {
        ImGui::TextWrapped("Smooths enlarged flat pixels while preserving fine detail at the rendering resolution. "
                           "The target controls the flat-pixel grid; detection is based on the image. Choose Box to keep 2D pixel edges sharp.");
        ImGui::TextDisabled("Adaptive style inspired by DuckStation.");
    } else {
        ImGui::TextWrapped("Averages equal blocks into the target, then enlarges with nearest-neighbour sampling for crisp 2D pixels.");
    }
    ImGui::TextWrapped("Off disables either style. Box targets divide the rendering scale exactly; automatic resolution changes use the nearest lower valid target. A 2x-to-1x reduction averages a 2x2 block, or four pixels.");
}

static void UsePack(const char *path)
{
    SDL_strlcpy(packEdit, path, sizeof(packEdit));
    if (HdTexOpen(path, packMessage, sizeof(packMessage)) > 0 || !path[0]) {
        SDL_strlcpy(portSettings.hdPackPath, path, sizeof(portSettings.hdPackPath));
        if (path[0]) {
            portSettings.hdTextures = 1;
        }
        Changed();
    }
}

// HD textures (hdtex.c): the player's own texture pack, made for DuckStation.
static void HdTextures(void)
{
    char *chosen = PickerTake(&packPicker);

    if (chosen) {
        UsePack(chosen);
        SDL_free(chosen);
    }
    if (!packEdit[0] && portSettings.hdPackPath[0]) {
        SDL_strlcpy(packEdit, portSettings.hdPackPath, sizeof(packEdit));
    }
    bool on = portSettings.hdTextures != 0;
    if (ImGui::Checkbox("HD textures (from your texture pack)", &on)) {
        portSettings.hdTextures = on;
        Changed();
    }
    ImGui::TextWrapped("NR74W's pack (a copy is kept with the port's source, in texture-packs) or any DuckStation "
                       "texture pack for SCUS-94351.");
    if (ImGui::Button("Download NR74W's pack")) {
        SDL_OpenURL("https://github.com/Yash-Singh1/wipeout-xl-rewrite/raw/main/texture-packs/"
                    "WipEout%202097-XL%20-%20DuckStation%20Pack%20(2026-04-18).zip");
    }
    if (HdTexCount() > 0) {
        ImGui::TextColored(ImVec4(0.5f, 1.0f, 0.5f, 1.0f), "%d replacement textures", HdTexCount());
        if (HdTexAbout()[0]) {
            ImGui::Indent();
            ImGui::TextDisabled("%s", HdTexAbout());
            ImGui::Unindent();
        }
    } else if (portSettings.hdPackPath[0] && !portSettings.hdTextures) {
        ImGui::TextDisabled("Opened when HD textures are on.");
    } else {
        ImGui::TextDisabled("No pack chosen.");
    }
    if (packMessage[0] && HdTexCount() == 0) {
        TextWrappedColored(ImVec4(1.0f, 0.5f, 0.4f, 1.0f), "%s", packMessage);
    }
#ifndef __EMSCRIPTEN__
    if (ImGui::Button("Choose the pack's .zip...")) {
        PickerOpen(&packPicker, false, packEdit);
    }
    ImGui::SameLine();
    if (ImGui::Button("... or its folder")) {
        PickerOpen(&packPicker, true, packEdit);
    }
    ImGui::SameLine();
#endif
    if (ImGui::Button("Forget it##pack")) {
        UsePack("");
        packMessage[0] = 0;
    }
    ImGui::SetNextItemWidth(-ImGui::CalcTextSize("Use this").x - ImGui::GetStyle().ItemSpacing.x -
                            ImGui::GetStyle().FramePadding.x * 2);
    ImGui::InputText("##pack", packEdit, sizeof(packEdit));
    ImGui::SameLine();
    if (ImGui::Button("Use this##pack")) {
        UsePack(packEdit);
    }
}

#ifndef __EMSCRIPTEN__
static void UpdateNoticeNavigation(void)
{
    // The alert owns controller navigation while it is visible.
    ImGuiIO &io = ImGui::GetIO();
    if (PortUpdateAvailable()) io.ConfigFlags |= ImGuiConfigFlags_NavEnableGamepad;
    else io.ConfigFlags &= ~ImGuiConfigFlags_NavEnableGamepad;
}

static void UpdateNotice(void)
{
    const char *version = PortUpdateAvailable();
    if (!version) return;
    const ImGuiViewport *view = ImGui::GetMainViewport();
    if (!ImGui::IsPopupOpen("Update available")) ImGui::OpenPopup("Update available");
    ImGui::SetNextWindowPos(ImVec2(view->WorkPos.x + view->WorkSize.x / 2,
                                  view->WorkPos.y + view->WorkSize.y / 2), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(SDL_min(view->WorkSize.x - 24.0f, 520.0f * ImGui::GetIO().FontGlobalScale), 0));
    if (ImGui::BeginPopupModal("Update available", nullptr,
                              ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings)) {
        ImGui::TextWrapped("An update for Wipeout XL Rewrite is available.");
        ImGui::TextWrapped("Latest version: %s", version);
        ImGui::TextWrapped("You are running %s.", PORT_VERSION);
        ImGui::Spacing();
        bool automatic = !portSettings.noUpdateCheck;
        if (ImGui::Checkbox("Check for updates automatically", &automatic)) {
            portSettings.noUpdateCheck = !automatic;
            Changed();
        }
        ImGui::Spacing();
        if (ImGui::Button("Later") || ImGui::IsKeyPressed(ImGuiKey_Escape) ||
            ImGui::IsKeyPressed(ImGuiKey_GamepadFaceRight, false)) {
            PortUpdateDismiss();
            ImGui::CloseCurrentPopup();
        }
        ImGui::SetItemDefaultFocus();
        ImGui::SameLine();
        if (ImGui::Button("View release")) {
            PortUpdateOpenRelease();
            PortUpdateDismiss();
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
}
#endif

static void Console(void)
{
    const ImGuiViewport *view = ImGui::GetMainViewport();

    // the whole window
    ImGui::SetNextWindowPos(view->WorkPos, ImGuiCond_Always);
    ImGui::SetNextWindowSize(view->WorkSize, ImGuiCond_Always);
    // see-through: the game goes on behind it
    ImGui::SetNextWindowBgAlpha(0.8f);
    float width = 720 * ImGui::GetIO().FontGlobalScale;
    if (!ImGui::Begin("Wipeout XL debug console   (~ closes it)", &consoleOpen,
                      ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize |
                          ImGuiWindowFlags_NoSavedSettings)) {
        ImGui::End();
        return;
    }
    ImGui::PushItemWidth(width * 0.55f);
    if (ImGui::BeginTabBar("tabs")) {
        if (ImGui::BeginTabItem("Stats", nullptr, FirstTab("stats"))) {
            bool showFps = portSettings.showFps != 0;
            if (ImGui::Checkbox("Show frame rate overlay", &showFps)) {
                portSettings.showFps = showFps;
                Changed();
            }
            ImGui::Separator();
            ImGui::Text("Display: %.1f frames a second", presentRate);
            ImGui::Text("Game:    %.1f frames a second (the console's rate is %d)", gameRate, portPal ? 25 : 30);
            ImGui::Text("Video fields: %llu", (unsigned long long)PsxFieldCount());
            float worst = 0;
            for (float t : frameTimes) {
                worst = t > worst ? t : worst;
            }
            char label[64];
            SDL_snprintf(label, sizeof(label), "frame time, worst %.1f ms", worst);
            ImGui::PlotLines("##frametimes", frameTimes, IM_ARRAYSIZE(frameTimes), frameTimeNext, label, 0.0f,
                             SDL_max(40.0f, worst), ImVec2(-1, 80 * ImGui::GetIO().FontGlobalScale));
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Graphics", nullptr, FirstTab("graphics"))) {
            if (ImGui::BeginCombo("Graphics backend", RenderBackendName(RenderActiveBackend()))) {
                for (int i = 0; i < RENDER_BACKEND_COUNT; i++) {
                    RenderBackend backend = (RenderBackend)i;
                    if (!RenderBackendAvailable(backend)) continue;
                    bool selected = backend == RenderActiveBackend();
                    if (ImGui::Selectable(RenderBackendName(backend), selected)) RenderRequestBackend(backend);
                    if (selected) ImGui::SetItemDefaultFocus();
                }
                ImGui::EndCombo();
            }
            if (RenderBackendError()[0]) ImGui::TextWrapped("%s", RenderBackendError());
            Resolution();
            ImGui::Separator();
            static const char *const distances[] = {"Console (pop-in at the original distance)", "Full (the whole track)"};
            int distance = portSettings.farView ? 1 : 0;
            if (ImGui::Combo("Draw distance", &distance, distances, IM_ARRAYSIZE(distances))) {
                portSettings.farView = distance;
                Changed();
            }
            ImGui::BeginDisabled(!portSettings.farView);
            bool fade = portSettings.fade != 0;
            if (ImGui::Checkbox("Fade distant scenery into the sky", &fade)) {
                portSettings.fade = fade;
                Changed();
            }
            bool farFlares = portSettings.farFlares != 0;
            if (ImGui::Checkbox("Engine flares on distant ships", &farFlares)) {
                portSettings.farFlares = farFlares;
                Changed();
            }
            ImGui::TextDisabled("The ships beyond the console's draw distance (it drew no flares there).");
            ImGui::EndDisabled();
            bool smoothTrack = !portSettings.consoleTrackDetail;
            if (ImGui::Checkbox("Smooth track detail", &smoothTrack)) {
                portSettings.consoleTrackDetail = !smoothTrack;
                Changed();
            }
            ImGui::TextDisabled("Off: the track's textures sharpen a row at a time as you get near, as on the console.");
            bool depthBuffer = !portSettings.consoleDepth;
            if (ImGui::Checkbox("Depth buffer", &depthBuffer)) {
                portSettings.consoleDepth = !depthBuffer;
                Changed();
            }
            ImGui::TextDisabled("Off: far polygons can be drawn over nearer ones, as on the console.");
            ImGui::Separator();
            const char *const rates[] = {"Uncapped", "Display refresh (VSync)", "Capped",
                                         portPal ? "PS1 original (25 fps)" : "PS1 original (30 fps)"};
            int rate = portSettings.frameRate;
            if (ImGui::Combo("Frame rate", &rate, rates, IM_ARRAYSIZE(rates))) {
                portSettings.frameRate = rate;
                Changed();
            }
#ifdef SDL_PLATFORM_MACOS
            if (portSettings.frameRate == FRAME_RATE_UNCAPPED) {
                ImGui::TextDisabled("Draws more than the display can show. VSync is smoother.");
            }
#endif
            if (portSettings.frameRate == FRAME_RATE_CAPPED) {
                int cap = portSettings.frameCap;
                if (ImGui::DragInt("Frames per second", &cap, 1.0f, 15, 1000)) {
                    portSettings.frameCap = SDL_clamp(cap, 15, 1000);
                    Changed();
                }
            }
            VideoStandard();
            ImGui::Separator();
            bool wide = portSettings.widescreen != 0;
            if (ImGui::Checkbox("Widescreen", &wide)) {
                portSettings.widescreen = wide;
                Changed();
            }
            bool fullscreen = (SDL_GetWindowFlags(window) & SDL_WINDOW_FULLSCREEN) != 0;
            if (ImGui::Checkbox("Full screen (Alt+Enter, F11)", &fullscreen)) {
                SDL_SetWindowFullscreen(window, fullscreen);
            }
            ImGui::Separator();
            HdTextures();
            Browser(); /* (a picker's, where the system has no file dialog) */
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Game", nullptr, FirstTab("game"))) {
#ifndef __EMSCRIPTEN__
            bool updates = !portSettings.noUpdateCheck;
            if (ImGui::Checkbox("Check for updates automatically", &updates)) {
                portSettings.noUpdateCheck = !updates;
                Changed();
            }
            DisabledWrapped("Checks GitHub once when the game starts and alerts you if a newer release is available.");
            ImGui::Separator();
#endif
            static const char *const steeringModes[] = {"Analog", "Digital"};
            if (ImGui::Combo("Stick steering", &portSettings.digitalSteering, steeringModes, IM_ARRAYSIZE(steeringModes))) {
                Changed();
            }
            DisabledWrapped("Analog steering follows how far you move the left stick. The D-pad and keyboard keep digital steering.");
            ImGui::Separator();
            TouchControls();
            ImGui::Separator();
            static const char *const padTypes[] = {"Automatic", "Digital pad", "NeGcon"};
            int padType = SDL_clamp(portSettings.negconPad, 0, 2);
            ImGui::SetNextItemWidth(ImGui::GetFontSize() * 10);
            if (ImGui::Combo("Controller##pad", &padType, padTypes, IM_ARRAYSIZE(padTypes))) {
                portSettings.negconPad = padType;
                PsxPadSetType(0, padType == 0 ? PAD_AUTO : padType == 2 ? PAD_NEGCON : PAD_DIGITAL);
                Changed();
            }
            DisabledWrapped("Automatic reads a neGcon from the adapter it is on - the raphnet PSX-to-USB one - "
                            "where the twist and its I, II and L are analogue. A neGcon twists to steer, with the "
                            "throttle, the fire and the left brake on those, and the game offers its own "
                            "configuration for them (WIPEOUT_PAD_TYPE=negcon says the same for one run).");
            ImGui::Separator();
            bool vibration = !portSettings.noRumble;
            if (ImGui::Checkbox("Controller vibration", &vibration)) {
                portSettings.noRumble = !vibration;
                Changed();
            }
            DisabledWrapped("The pads shake at a hit, and growl with the launch thrust: the throttle's amount, which "
                            "the digital face buttons cannot show and the original's analogue throttle could.");
            ImGui::BeginDisabled(!vibration);
            int strength = portSettings.rumbleStrength > 0 ? portSettings.rumbleStrength : 100;
            ImGui::SetNextItemWidth(ImGui::GetFontSize() * 14);
            if (ImGui::SliderInt("Strength##rumble", &strength, 50, 300, "%d%%")) {
                portSettings.rumbleStrength = strength;
            }
            if (ImGui::IsItemDeactivatedAfterEdit()) {
                Changed();
            }
            ImGui::EndDisabled();
            ImGui::Separator();
            bool focusPause = !portSettings.noFocusPause;
            if (ImGui::Checkbox("Pause the game when the window loses focus", &focusPause)) {
                portSettings.noFocusPause = !focusPause;
                Changed();
            }
            DisabledWrapped("A race pauses, as with Start, when another window is chosen (one player's races).");
            ImGui::Separator();
            static const char *const surroundNames[] = {"Off", "Pro Logic receiver", "Headphones"};
            ImGui::SetNextItemWidth(ImGui::GetFontSize() * 12);
            if (ImGui::Combo("Dolby Surround", &portSettings.surround, surroundNames, IM_ARRAYSIZE(surroundNames))) {
                Changed();
            }
            DisabledWrapped("With Stereo chosen in the game's sound options, the console encoded its sound effects "
                            "for a Dolby Pro Logic receiver's rear speakers: the right channel's phase inverted. Off, they "
                            "play in phase. Pro Logic receiver: the console's encoding. Headphones: as a receiver plays "
                            "them, from behind (and the sides' front speakers for the ones panned).");
            ImGui::Separator();
            bool skip = portSettings.skipIntro != 0;
            if (ImGui::Checkbox("Skip the intro movie at start-up", &skip)) {
                portSettings.skipIntro = skip;
                Changed();
            }
            bool logos = portSettings.skipLogos != 0;
            if (ImGui::Checkbox("Skip the logos at start-up (straight to the title screen)", &logos)) {
                portSettings.skipLogos = logos;
                Changed();
            }
            ImGui::Separator();
            bool record = portSettings.recordReplays != 0;
            if (ImGui::Checkbox("Record every session as a replay (from the next start)", &record)) {
                portSettings.recordReplays = record;
                Changed();
            }
            if (PortRecordDir()) {
                ImGui::TextWrapped("Recording this session to %s", PortRecordDir());
                if (ImGui::Button("Show replay folder")) {
                    OpenFolder(PortRecordDir());
                }
            }
            ImGui::Separator();
            Music();
            Browser(); /* (a picker's, where the system has no file dialog) */
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Recorder", nullptr,
                                FirstTab("recorder") | (showRecorder ? ImGuiTabItemFlags_SetSelected : 0))) {
            showRecorder = false;
            RecorderTab();
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Saves", nullptr, FirstTab("saves"))) {
            SavesTab();
            Browser(); /* (a picker's, where the system has no file dialog) */
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Files", nullptr, FirstTab("files"))) {
#ifndef __EMSCRIPTEN__
            XlDisc(); /* (the web page chooses the disc) */
            ImGui::Separator();
#endif
            Browser(); /* (a picker's, where the system has no file dialog) */
            ImGui::TextUnformatted("Settings file");
            ImGui::TextWrapped("%s", PortSettingsPath());
            if (ImGui::Button("Show settings folder")) {
                OpenFolder(PortDataFolder());
            }
            if (PortPortable()) {
                DisabledWrapped("Portable: portable.txt is beside the program, so its files stay in its folder.");
            }
            if (PortDataFolderNote()[0]) {
                TextWrappedColored(ImVec4(1.0f, 0.8f, 0.3f, 1.0f), "%s", PortDataFolderNote());
            }
            if (PortSettingsProblem()[0]) {
                TextWrappedColored(ImVec4(1.0f, 0.5f, 0.4f, 1.0f), "%s", PortSettingsProblem());
            }
            ImGui::Separator();
            if (*PortTracksFolder()) {
                ImGui::TextUnformatted("Concept tracks");
                ImGui::TextWrapped("%s", PortTracksFolder());
                if (ImGui::Button("Show tracks folder") && SDL_CreateDirectory(PortTracksFolder())) {
                    OpenFolder(PortTracksFolder());
                }
                DisabledWrapped("Add trusted .trk files here and restart the game to race them.");
                ImGui::Separator();
            }
            ImGui::TextUnformatted("Memory cards (saves) in use");
            ImGui::TextWrapped("%s", portConfig.savePath ? portConfig.savePath : "");
            if (ImGui::Button("Show saves folder") && portConfig.savePath) {
                OpenFolder(portConfig.savePath);
            }
            ImGui::Spacing();
            ImGui::TextUnformatted("Saves folder (empty: the settings folder)");
            ImGui::SetNextItemWidth(-1);
            ImGui::InputText("##savedir", saveDirEdit, sizeof(saveDirEdit));
            if (ImGui::Button("Use this folder")) {
                SDL_strlcpy(portSettings.saveDir, saveDirEdit, sizeof(portSettings.saveDir));
                Changed();
            }
            ImGui::SameLine();
            if (ImGui::Button("Default")) {
                saveDirEdit[0] = 0;
                portSettings.saveDir[0] = 0;
                Changed();
            }
            const char *configured = portSettings.saveDir[0] ? portSettings.saveDir : PortDataFolder();
            if (PortSavesFolderNote()[0]) {
                TextWrappedColored(ImVec4(1.0f, 0.8f, 0.3f, 1.0f), "%s", PortSavesFolderNote());
            } else if (portConfig.savePath && strncmp(configured, portConfig.savePath, strlen(configured)) != 0) {
                ImGui::TextColored(ImVec4(1.0f, 0.8f, 0.3f, 1.0f), "Takes effect at the next start.");
            }
#ifndef __EMSCRIPTEN__
            ImGui::Spacing();
            ImGui::TextUnformatted("Unpacked discs folder (empty: the settings folder)");
            ImGui::SetNextItemWidth(-1);
            ImGui::InputText("##discdir", discDirEdit, sizeof(discDirEdit));
            if (ImGui::Button("Use this folder##discdir")) {
                discDirMessage[0] = 0;
                if (!discDirEdit[0] || PortFolderWritable(discDirEdit)) {
                    SDL_strlcpy(portSettings.discDir, discDirEdit, sizeof(portSettings.discDir));
                    Changed();
                } else {
                    SDL_snprintf(discDirMessage, sizeof(discDirMessage), "%s cannot be written.", discDirEdit);
                }
            }
            ImGui::SameLine();
            if (ImGui::Button("Default##discdir")) {
                discDirEdit[0] = discDirMessage[0] = 0;
                portSettings.discDir[0] = 0;
                Changed();
            }
            if (discDirMessage[0]) {
                TextWrappedColored(ImVec4(1.0f, 0.5f, 0.4f, 1.0f), "%s", discDirMessage);
            }
            DisabledWrapped("An archive or CHD is unpacked once, into discs in this folder (up to about 700 MB). After "
                            "a change it is unpacked again there; the old discs folder can then be deleted.");
#endif
            ImGui::Separator();
            OriginalWipeout();
            ImGui::Separator();
            Wipeout64();
            ImGui::EndTabItem();
        }
        ImGui::EndTabBar();
    }
    ImGui::PopItemWidth();
    if (PORT_VERSION[0]) {
        // the build's version (CMakeLists.txt), dim in the bottom right corner, over whatever is there
        char version[96];
        SDL_snprintf(version, sizeof(version), "Version %s", PORT_VERSION);
        ImVec2 size = ImGui::CalcTextSize(version), pos = ImGui::GetWindowPos(), extent = ImGui::GetWindowSize();
        ImVec2 padding = ImGui::GetStyle().WindowPadding;
        ImGui::GetWindowDrawList()->AddText(ImVec2(pos.x + extent.x - padding.x - size.x, pos.y + extent.y - padding.y - size.y),
                                            ImGui::GetColorU32(ImGuiCol_TextDisabled), version);
    }
    ImGui::End();
}

extern "C" void DebugUiSplash(const char *text, float fraction)
{
    if (!ready) {
        return;
    }
    int width, height;
    SDL_GetWindowSizeInPixels(window, &width, &height);
    FitToWindow();
    RenderImGuiNewFrame();
    ImGui_ImplSDL3_NewFrame();
    ImGui::NewFrame();
    const ImGuiViewport *view = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(ImVec2(view->Pos.x + view->Size.x / 2, view->Pos.y + view->Size.y / 2), ImGuiCond_Always,
                            ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(view->Size.x * 0.7f, 0), ImGuiCond_Always);
    ImGui::Begin("##splash", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                                          ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBackground);
    ImGui::TextWrapped("%s", text);
    if (fraction >= 0) {
        ImGui::ProgressBar(SDL_clamp(fraction, 0.0f, 1.0f), ImVec2(-1, 0));
    }
    ImGui::End();
    ImGui::Render();
    GpuClearWindow(0.0f, 0.0f, 0.18f);
    RenderImGuiDraw(ImGui::GetDrawData());
    RenderPresent();
}

// Map the presented image back to the console, including the cropped
// widescreen columns. ImGui reports logical coordinates on Retina screens.
static void FlightPicking(PortFlight &f, const ImGuiViewport *view, float em, ImVec4 accent)
{
    if (f.width <= 0 || f.height <= 0 || f.columns <= 0 || f.lines <= 0) return;
    const float sx = view->Size.x * f.width / f.columns, sy = view->Size.y * f.height / f.lines;
    const float cx = view->Pos.x + view->Size.x * (f.pictureX + f.width * .5f);
    const float top = view->Pos.y + view->Size.y * f.pictureY;
    ImVec2 mouse = ImGui::GetMousePos();
    if (!f.pixels && ImGui::IsMouseClicked(ImGuiMouseButton_Left) && !ImGui::GetIO().WantCaptureMouse &&
        !ImGui::IsAnyItemActive() && !ImGui::IsMouseDown(ImGuiMouseButton_Right) &&
        SDL_fabsf(mouse.x - cx) < sx * f.columns * .5f && mouse.y >= top && mouse.y < top + sy * f.lines) {
        f.pickX = 160 + (mouse.x - cx) / sx;
        f.pickY = (mouse.y - top) / sy;
        f.pick = 1;
    }
    if (!f.outlined || !f.selected.hit.depth || f.selected.hit.sky || !f.selected.visible) return;
    ImDrawList *draw = ImGui::GetBackgroundDrawList();
    const float margin = em * .35f;
    float x0 = cx + (f.x0 - 160) * sx - margin, y0 = top + f.y0 * sy - margin;
    float x1 = cx + (f.x1 - 160) * sx + margin, y1 = top + f.y1 * sy + margin;
    float arm = SDL_min(.8f * em, SDL_min(x1 - x0, y1 - y0) * .35f);
    for (int i = 0; i < 4; ++i) {
        ImVec2 p(i & 1 ? x1 : x0, i & 2 ? y1 : y0);
        ImVec2 corner[3] = {{p.x + (i & 1 ? -arm : arm), p.y}, p, {p.x, p.y + (i & 2 ? -arm : arm)}};
        draw->AddPolyline(corner, 3, IM_COL32(10,16,20,215), 0, em * .25f);
        draw->AddPolyline(corner, 3, ImGui::GetColorU32(accent), 0, em * .12f);
    }
}

static void FlightEye(ImVec2 centre, float em, ImU32 ink, bool hidden)
{
    ImDrawList *draw = ImGui::GetWindowDrawList();
    const float x = centre.x, y = centre.y, r = .59f*em;
    for (int side : {-1, 1})
        draw->AddBezierCubic({x-r,y}, {x-r*.45f,y+side*r*.83f}, {x+r*.45f,y+side*r*.83f},
                             {x+r,y}, ink, em*.1f);
    draw->AddCircleFilled(centre, .23f*em, ink);
    if (hidden) draw->AddLine({x-r,y-r*.85f}, {x+r,y+r*.85f}, ink, em*.12f);
}

static void FlightLayers(PortFlight &f, float em, ImVec4 accent)
{
    const bool hidden = f.hideRoad || f.hideScene || f.hideSky;
    if (ImGui::Button("##visibility", {2.3f*em, 0})) ImGui::OpenPopup("##layers");
    const ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
    FlightEye({(a.x+b.x)*.5f, (a.y+b.y)*.5f}, em,
              hidden ? ImGui::GetColorU32(accent) : ImGui::GetColorU32(ImGuiCol_Text), hidden);
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Scene visibility");
    ImGui::SetNextWindowPos({a.x,b.y+em*.35f});
    ImGui::PushStyleColor(ImGuiCol_PopupBg, ImVec4(.09f,.105f,.13f,1));
    ImGui::PushStyleColor(ImGuiCol_HeaderHovered, ImVec4(.20f,.25f,.32f,1));
    if (ImGui::BeginPopup("##layers")) {
        auto layer = [&](const char *label, int &off) {
            ImVec2 pos = ImGui::GetCursorScreenPos();
            if (ImGui::Selectable(label, false, ImGuiSelectableFlags_NoAutoClosePopups, {9*em, 1.5f*em})) off = !off;
            FlightEye({pos.x+8*em, pos.y+.75f*em}, em,
                      ImGui::GetColorU32(off ? ImGuiCol_TextDisabled : ImGuiCol_Text), off);
        };
        ImGui::PushStyleVar(ImGuiStyleVar_SelectableTextAlign, {0,.5f});
        layer("Track", f.hideRoad);
        layer("Scenery", f.hideScene);
        layer("Skybox", f.hideSky);
        ImGui::PopStyleVar();
        ImGui::EndPopup();
    }
    ImGui::PopStyleColor(2);
}

static void FlightDetails(PortFlight &f, float em, ImVec4 accent, ImVec4 muted)
{
    const FlightSelection &s = f.selected;
    ImGui::Separator();
    ImGui::AlignTextToFramePadding();
    ImGui::TextColored(muted, "%s", !s.hit.depth ? "SELECTION" : s.hit.sky ? "SKYBOX" : s.hit.model ? "SCENERY" : "TRACK");
    if (!s.hit.depth) {
        ImGui::TextDisabled("Click an object to inspect it");
        return;
    }
    ImGui::SameLine();
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x - 4*em);
    if (ImGui::Button("Clear", {4*em,0})) {
        f.selected = {};
        return;
    }
    ImGui::TextColored(accent, "%s", s.name);
    ImGui::TextUnformatted(s.detail);
    if (s.hit.sky) {
        if (*s.motion) ImGui::TextWrapped("%s", s.motion);
        if (ImGui::Button("Open skybox", {-1,0})) f.studio.request = s.hit.model;
    } else {
        ImGui::TextColored(muted, "X %.0f   Y %.0f   Z %.0f", s.centre[0], -s.centre[1], s.centre[2]);
        if (!s.visible) ImGui::TextDisabled("Hidden");
        if (*s.motion) ImGui::TextWrapped("%s", s.motion);
        ImGui::Spacing();
        if (s.hit.model) {
            if (ImGui::Button("Frame object", {em*7,0})) f.focus = 1;
            ImGui::SameLine();
            if (ImGui::Button(!s.live && (*s.motion || *s.material) ? "Open animation" : "Open model", {-1,0})) f.studio.request = s.hit.model;
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("Isolate this object    O");
        } else if (ImGui::Button("Go to section", {-1,0})) f.focus = 1;
    }
    if (*s.material) ImGui::TextWrapped("%s", s.material);
}

static void FlightNavigator(PortFlight &f, float em, ImVec4 accent, ImVec4 muted)
{
    ImGui::TextColored(muted, "NAVIGATOR");
    ImGui::SameLine();
    const float right = ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x;
    char section[32];
    SDL_snprintf(section,sizeof(section),"Section %03d",f.section);
    ImGui::SetCursorPosX(right - ImGui::CalcTextSize(section).x);
    ImGui::TextUnformatted(section);
    // Reserve the same space for the camera and selection before and after a pick.
    const float width = ImGui::GetContentRegionAvail().x;
    const float size = SDL_min(width, SDL_max(7*em, ImGui::GetContentRegionAvail().y - 16*em));
    const ImVec2 start = ImGui::GetCursorScreenPos();
    const ImVec2 origin(start.x+(width-size)*.5f, start.y);
    ImGui::InvisibleButton("##map", {width, size});
    ImDrawList *draw = ImGui::GetWindowDrawList();
    draw->AddRectFilled(start, {start.x+width,start.y+size}, IM_COL32(25,27,31,255),em*.2f);
    const float scale = (size - 2*em) / f.span;
    auto project = [&](float x, float z) {
        return ImVec2(origin.x + size*.5f + (x-f.midX)*scale, origin.y + size*.5f - (z-f.midZ)*scale);
    };
    const ImVec2 mouse = ImGui::GetMousePos();
    float best = width*width + size*size;
    auto seek = [&](ImVec2 a, int section) {
        if (!ImGui::IsItemActive()) return;
        const float dx = mouse.x - a.x, dy = mouse.y - a.y;
        if (dx*dx + dy*dy < best) {
            best = dx*dx + dy*dy;
            f.seek = section;
        }
    };
    const FlightRun &run = f.run;
    const ImU32 road = IM_COL32(205,213,225,255);
    for (int i = 0; i < f.count; ++i) {
        const FlightSegment &s = f.map[i];
        const ImVec2 a = project(s.x, s.z), b = project(s.endX, s.endZ);
        draw->AddLine(a, b, run.active ? IM_COL32(77,87,102,255) : road, em*.20f);
        if (!run.active) seek(a, s.section);
    }
    // Show the chosen fork and progress. Dragging follows this route too.
    if (run.active) {
        for (int i=0; i<run.count; ++i) {
            const FlightPoint &a = run.points[i], &b = run.points[(i+1)%run.count];
            const ImVec2 begin = project(a.xyz[0],a.xyz[2]), end = project(b.xyz[0],b.xyz[2]);
            draw->AddLine(begin, end, a.at < run.distance ? ImGui::GetColorU32(accent) : road, em*.20f);
            seek(begin, a.section);
        }
    }
    ImVec2 p = project(f.x, f.z);
    p.x = SDL_clamp(p.x, origin.x+em, origin.x+size-em);
    p.y = SDL_clamp(p.y, origin.y+em, origin.y+size-em);
    const float x = SDL_sinf(f.yaw)*em, y = -SDL_cosf(f.yaw)*em;
    const ImVec2 a(p.x+x,p.y+y), b(p.x-.6f*(x+y),p.y+.6f*(x-y)), c(p.x-.6f*(x-y),p.y-.6f*(x+y));
    draw->AddTriangle(a, b, c, IM_COL32(10,14,15,255), em*.3f);
    draw->AddTriangleFilled(a, b, c, ImGui::GetColorU32(accent));
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Drag to jump to a section");
}

static void FlightInspector(PortFlight &f, float em, ImVec4 accent, ImVec4 muted)
{
    if (f.map) FlightNavigator(f, em, accent, muted);
    ImGui::Spacing();
    ImGui::TextColored(muted, "CAMERA");
    ImGui::SameLine();
    char angles[48];
    SDL_snprintf(angles, sizeof(angles), "Yaw %.0f°    Pitch %.0f°", f.yaw * 57.29578f, -f.pitch * 57.29578f);
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x - ImGui::CalcTextSize(angles).x);
    ImGui::TextUnformatted(angles);
    float half = (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x) * .5f;
    if (ImGui::Button("Opening view", {half,0})) f.seek = FLIGHT_OPENING;
    ImGui::SameLine();
    if (ImGui::Button("Frame section", {-1,0})) f.seek = f.section;
    ImGui::Spacing();
    FlightDetails(f, em, accent, muted);
}

// The stage uses the entire viewport. Its transport stays at the bottom,
// with the ruler, curve lanes and all key markers sharing one time scale.
static bool Transport(int direction, bool key, bool playing, const char *hint)
{
    float em = ImGui::GetFontSize();
    ImGui::InvisibleButton(hint, ImVec2(em*2.1f, em*1.9f));
    bool hover = ImGui::IsItemHovered();
    ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
    float x = (a.x+b.x)/2, y = (a.y+b.y)/2, r = em*.36f;
    ImDrawList *d = ImGui::GetWindowDrawList();
    ImU32 ink = direction ? IM_COL32(213,220,232,255) : IM_COL32(15,25,37,255);
    if (hover || !direction)
        d->AddRectFilled(a,b,direction ? IM_COL32(66,73,84,255) : hover ? IM_COL32(144,204,255,255) : IM_COL32(106,183,255,255),em*.22f);
    if (direction == 0 && playing) {
        for (int i : {-1, 1}) d->AddRectFilled({x+i*r*.48f-r*.23f,y-r},{x+i*r*.48f+r*.23f,y+r},ink);
    } else {
        float step = direction ? direction*r*.8f : r;
        if (key) d->AddQuadFilled({x-step*.9f,y},{x,y-r},{x+step*.9f,y},{x,y+r},ink);
        else d->AddTriangleFilled({x-step*.65f,y-r},{x+step*.85f,y},{x-step*.65f,y+r},ink);
        if (direction) d->AddLine({x+step*1.35f,y-r},{x+step*1.35f,y+r},ink,em*.12f);
    }
    if (hover) ImGui::SetTooltip("%s",hint);
    return ImGui::IsItemClicked();
}

static void FlightTimeline(FlightStudio &s, float em)
{
    if (Transport(-1,true,false,"Previous key   Shift + Left")) PortFlightStep(-1,1);
    ImGui::SameLine();
    if (Transport(-1,false,false,"Previous frame   Left")) PortFlightStep(-1,0);
    ImGui::SameLine();
    if (Transport(0,false,s.playing,"Play / pause   Space")) PortFlightToggle();
    ImGui::SameLine();
    if (Transport(1,false,false,"Next frame   Right")) PortFlightStep(1,0);
    ImGui::SameLine();
    if (Transport(1,true,false,"Next key   Shift + Right")) PortFlightStep(1,1);
    ImGui::SameLine(0,em);
    ImGui::AlignTextToFramePadding();
    ImGui::SetNextItemWidth(em*4.5f);
    int frame = (int)s.frame;
    if (ImGui::DragInt("##frame",&frame,1,0,s.length,"%d",ImGuiSliderFlags_AlwaysClamp)) {
        s.frame = frame;
        s.playing = 0;
    }
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Drag to scrub    Ctrl + click to enter a frame");
    ImGui::SameLine();
    ImGui::Text("/ %d frames",s.length);
    ImGui::SameLine();
    ImGui::TextDisabled("%.2f s", s.frame/30.);
    float width = ImGui::GetWindowSize().x;
    ImGui::SameLine(width-em*12);
    bool loop = s.loop;
    if (ImGui::Checkbox("Loop",&loop)) s.loop = loop;
    ImGui::SameLine();
    char label[32];
    SDL_snprintf(label,sizeof(label),"%.2gx",s.speed);
    ImGui::SetNextItemWidth(em*5.5f);
    if (ImGui::BeginCombo("##rate",label)) {
        for (double rate : {.1,.25,.5,1.,2.}) {
            SDL_snprintf(label,sizeof(label),"%.2gx",rate);
            if (ImGui::Selectable(label,s.speed == rate)) s.speed = rate;
        }
        ImGui::EndCombo();
    }
    ImGui::Separator();
    ImDrawList *d = ImGui::GetWindowDrawList();
    ImVec2 origin = ImGui::GetCursorScreenPos();
    float left = origin.x+em*7, right = origin.x+ImGui::GetContentRegionAvail().x-em*1.5f;
    float top = origin.y, bottom = top+ImGui::GetContentRegionAvail().y;
    float row = (bottom-top-em*2.5f)/3;
    if (right <= left || row < 1) return;
    ImGui::InvisibleButton("##scrub",{right-origin.x+em, bottom-top});
    const ImU32 playhead = IM_COL32(104,187,255,255), key = IM_COL32(255,192,96,255);
    auto x = [&](double frame) { return left+(right-left)*(float)(frame/s.length); };
    float mouse = ImGui::GetMousePos().x;
    double target = SDL_round(SDL_clamp((mouse-left)/(right-left),0.f,1.f)*(double)s.length);
    int snap = -1;
    float best = em*.55f;
    for (int i=0; i<s.count; ++i) {
        float delta = SDL_fabsf(mouse-x(s.keys[i]));
        if (delta < best) { best = delta; snap = i; }
    }
    if (snap >= 0 && ImGui::GetMousePos().y < top+em*2.5f) target = s.keys[snap];
    if (ImGui::IsItemActive()) {
        s.playing = 0;
        s.frame = SDL_clamp(target,0,s.length);
    }
    if (ImGui::IsItemHovered() && mouse >= left-em) {
        d->AddLine({mouse,top},{mouse,bottom},IM_COL32(255,255,255,70));
        if (snap >= 0) ImGui::SetTooltip("Key %d    Frame %d    %.2f s",snap+1,s.keys[snap],s.keys[snap]/30.);
        else ImGui::SetTooltip("Frame %.0f    %.2f s",target,target/30.);
    }
    ImU32 muted = IM_COL32(155,166,183,255);
    for (int i=0; i<3; ++i) {
        float y = top+2.5f*em+i*row;
        d->AddRectFilled({left,y},{right,y+row-1},IM_COL32(34,39,47,255));
        d->AddText({origin.x+em*.35f,y+row*.5f-em*.5f},muted,i == 0 ? (s.material ? "Material" : "Position") : i == 1 ? "Rotation" : "Visibility");
    }
    double step = 1;
    while (step*(right-left)/s.length < 4*em) step *= 2;
    for (double tick=0; tick<s.length; tick+=step*.25) {
        bool major = SDL_fmod(tick,step)==0;
        float px=x(tick);
        d->AddLine({px,top+em*(major ? 1.1f : 1.45f)},{px,major ? bottom : top+em*1.8f},IM_COL32(135,156,177,66));
        if (major && px < right-2.5f*em) {
            SDL_snprintf(label,sizeof(label),"%.0f",tick);
            d->AddText({px-em*.2f,top},muted,label);
        }
    }
    SDL_snprintf(label,sizeof(label),"%d",s.length);
    d->AddText({right-ImGui::CalcTextSize(label).x*.5f,top},muted,label);
    const ImU32 axes[] = {IM_COL32(246,125,125,255),IM_COL32(112,209,154,255),IM_COL32(112,170,255,255)};
    for (int lane=0; lane<3; ++lane) {
        float y = top+2.5f*em+row*lane;
        if (lane == 0 && s.material) {
            if (s.count) {
                for (int i=0; i<s.count; i++) {
                    float a=x(s.keys[i]), b=i+1<s.count ? x(s.keys[i+1]) : right;
                    bool here = s.frame >= s.keys[i] && (i+1 == s.count || s.frame < s.keys[i+1]);
                    d->AddRectFilled({a,y+2},{b-1,y+row-3},here ? IM_COL32(53,118,179,255) : IM_COL32(56,68,83,255));
                    if (b-a > em*2) {
                        SDL_snprintf(label,sizeof(label),"%d",i+1);
                        d->AddText({a+em*.4f,y+row*.5f-em*.5f},IM_COL32_WHITE,label);
                    }
                }
            } else d->AddText({left+em*.5f,y+row*.5f-em*.5f},muted,s.motion);
            continue;
        }
        bool varying = false;
        for (int axis=0; axis<(lane==2 ? 1 : 3); ++axis) {
            auto value = [&](const FlightPose &p) {
                return lane==2 ? (double)p.visible : lane==1 ? p.rotation[axis] : p.position[axis]*(axis==1 ? -1 : 1);
            };
            double lo=value(s.samples[0]),hi=lo;
            for (auto &p : s.samples) { lo=SDL_min(lo,value(p)); hi=SDL_max(hi,value(p)); }
            if (hi-lo < .001) continue;
            varying = true;
            ImVec2 points[FLIGHT_SAMPLES];
            for (int i=0; i<FLIGHT_SAMPLES; ++i) {
                float u=(float)i/(FLIGHT_SAMPLES-1), v=(float)((value(s.samples[i])-lo)/(hi-lo));
                points[i]={left+u*(right-left),y+row*(.83f-.66f*v)};
            }
            d->AddPolyline(points,FLIGHT_SAMPLES,lane==2 ? muted : axes[axis],0,em*.11f);
        }
        if (!varying) {
            if (lane!=2) d->AddLine({left,y+row*.5f},{right,y+row*.5f},IM_COL32(95,108,128,175));
            if (lane==2) d->AddText({left+em*.5f,y+row*.5f-em*.5f},muted,s.pose.visible ? "Shown" : "Hidden");
        }
    }
    if (s.count) {
        d->AddText({origin.x+em*.35f,top+1.32f*em},muted,"Keys");
        for (int i=0; i<s.count; ++i) {
            float px=x(s.keys[i]), y=top+em*1.82f,r=em*.34f;
            d->AddLine({px,y},{px,bottom},IM_COL32(255,192,96,54));
            d->AddQuadFilled({px-r,y},{px,y-r},{px+r,y},{px,y+r},key);
        }
    }
    float now=x(s.frame);
    d->AddLine({now,top+em*.9f},{now,bottom},playhead,em*.13f);
    d->AddTriangleFilled({now-em*.39f,top+em},{now+em*.39f,top+em},{now,top+em*1.5f},playhead);
}

static void FlightStudioView(PortFlight &f, const ImGuiViewport *v, float em, float bar, ImGuiWindowFlags flags, ImVec4 muted)
{
    FlightStudio &s = f.studio;
    float width = v->Size.x, height = v->Size.y;
    float timeline = s.length > 0 ? SDL_ceilf(SDL_min(em*12, height*.34f)) : bar;
    s.shift = (f.lines ? f.lines : 240) * (timeline-bar) / (320*height);
    ImGui::SetNextWindowPos(v->Pos);
    ImGui::SetNextWindowSize({width,bar});
    ImGui::Begin("##animation-bar",nullptr,flags);
    if (ImGui::Button("<  Track")) s.request = nullptr;
    ImGui::SameLine(0,em);
    const bool moving = s.radius > 1 && s.length > 0;
    const ImGuiStyle &style = ImGui::GetStyle();
    float actions = ImGui::CalcTextSize("Show in track").x + ImGui::CalcTextSize("Reset view").x
                  + 4*style.FramePadding.x + style.ItemSpacing.x;
    if (moving) {
        actions += ImGui::CalcTextSize("Show path").x + ImGui::CalcTextSize("Follow").x
                 + 2*(ImGui::GetFrameHeight() + style.ItemInnerSpacing.x + style.ItemSpacing.x);
    }
    const bool browse = f.clipCount || (f.selected.hit.model && f.selected.hit.model != s.model);
    const char *type = s.sky ? "Skybox" : s.length ? "Animation" : "Object";
    char name[17];
    SDL_snprintf(name,sizeof(name),"%.16s",f.selected.hit.sprite && s.model==f.selected.hit.model ? f.selected.name : s.model);
    float available = width - style.WindowPadding.x - actions - ImGui::GetCursorPosX() - em;
    if (browse) available -= ImGui::CalcTextSize("Browse clips").x + 2*style.FramePadding.x + em;
    float nameWidth = ImGui::CalcTextSize(name).x;
    if (available >= nameWidth + ImGui::CalcTextSize(type).x + style.ItemSpacing.x) {
        ImGui::TextColored(muted,"%s",type);
        ImGui::SameLine();
    }
    if (available >= nameWidth) ImGui::TextUnformatted(name);
    if (browse) {
        ImGui::SameLine(0,em);
        static char filter[40];
        if (ImGui::Button("Browse clips")) {
            filter[0] = 0;
            ImGui::OpenPopup("##clips");
        }
        ImGui::SetNextWindowPos({ImGui::GetItemRectMin().x,v->Pos.y+bar});
        ImGui::SetNextWindowSize({em*23,0});
        ImGui::SetNextWindowSizeConstraints({0,0},{em*23,height*.67f});
        if (ImGui::BeginPopup("##clips")) {
            if (f.clipCount > 10) {
                ImGui::SetNextItemWidth(-1);
                ImGui::InputTextWithHint("##filter", "Filter by object, lap or section", filter, sizeof(filter));
            }
            auto entry = [&](const char *model, const char *name, const char *type) {
                ImGui::PushID((const void *)model);
                if (ImGui::Selectable(name, model == s.model)) s.request = model;
                ImGui::SameLine(em*12);
                ImGui::TextDisabled("%s", type);
                ImGui::PopID();
            };
            if (f.selected.hit.model) {
                ImGui::SeparatorText("Selected on track");
                entry(f.selected.hit.model, f.selected.name, f.selected.hit.sky ? "Skybox" : "Selection");
            }
            bool found = false;
            for (int group=0; group<2; ++group) {
                bool heading = false;
                for (int i=0; i<f.clipCount; ++i) {
                    const auto &c = f.clips[i];
                    if (c.model == f.selected.hit.model || group != (c.order != 256)) continue;
                    if (*filter && !SDL_strcasestr(c.name,filter) && !SDL_strcasestr(c.label,filter)) continue;
                    if (!heading) ImGui::SeparatorText(group ? "Race events" : "Ambient motion");
                    found = heading = true;
                    entry(c.model, c.name, c.label);
                }
            }
            if (*filter && !found) ImGui::TextDisabled("No matching clips");
            ImGui::EndPopup();
        }
    }
    ImGui::SameLine(width - style.WindowPadding.x - actions);
    if (moving) {
        bool path=s.path, follow=s.follow;
        if (ImGui::Checkbox("Show path",&path)) s.path=path;
        ImGui::SameLine();
        if (ImGui::Checkbox("Follow",&follow)) {
            s.follow=follow;
            s.zoom=1;
            s.offset[0]=s.offset[1]=s.offset[2]=0;
        }
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Keep the moving object in the centre");
        ImGui::SameLine();
    }
    if (ImGui::Button("Show in track")) {
        s.showInTrack = 1;
        s.request = nullptr;
    }
    if (ImGui::IsItemHovered()) ImGui::SetTooltip(s.sky ? "Return to the track facing this direction" :
                                                         "Select and frame this object on the track");
    ImGui::SameLine();
    if (ImGui::Button("Reset view")) PortFlightResetView();
    ImGui::End();
    ImGui::SetNextWindowPos({v->Pos.x,v->Pos.y+height-timeline});
    ImGui::SetNextWindowSize({width,timeline});
    ImGui::Begin("##animation-time",nullptr,flags);
    if (s.length > 0) FlightTimeline(s,em);
    else ImGui::TextColored(muted,"%s     %d vertices     %d %s",*s.motion ? s.motion : "Static mesh",s.vertices,s.faces,s.faces==1 ? "face" : "faces");
    ImGui::End();

    ImDrawList *d = ImGui::GetBackgroundDrawList();
    float top = v->Pos.y+bar, bottom = v->Pos.y+height-timeline;
    d->PushClipRect({v->Pos.x,top},{v->Pos.x+width,bottom},true);
    if (s.path && s.length > 0 && f.lines > 0 && f.columns > 0) {
        auto project = [&](int i) {
            return ImVec2(v->Pos.x+width*(.5f+s.route[i][0]*160*f.width/f.columns),
                          v->Pos.y+height*(.5f+s.route[i][1]*160*f.height/f.lines));
        };
        for (int i=1; i<FLIGHT_SAMPLES; ++i) {
            if (s.route[i-1][2] > 16 && s.route[i][2] > 16)
                d->AddLine(project(i-1),project(i),IM_COL32(137,194,251,170),em*.12f);
        }
        for (int i=0; i<s.count; ++i) {
            int at = SDL_clamp((int)SDL_round(s.keys[i]*(FLIGHT_SAMPLES-1.)/s.length),0,FLIGHT_SAMPLES-1);
            if (s.route[at][2] > 16)
                d->AddCircleFilled(project(at),em*.25f,IM_COL32(255,192,96,255));
        }
        if (s.route[FLIGHT_SAMPLES][2] > 16)
            d->AddCircle(project(FLIGHT_SAMPLES),em*.5f,IM_COL32(240,246,255,240),0,em*.1f);
    }
    float x=v->Pos.x+em*1.35f;
    ImU32 grey=IM_COL32(183,193,208,255);
    d->AddText({x,top+em},IM_COL32_WHITE,*s.motion ? s.motion : "Static mesh");
    if (*s.trigger) d->AddText({x,top+em*2.45f},grey,s.trigger);
    if (!s.pose.visible) d->AddText({x,top+em*4},IM_COL32(255,192,96,255),"Hidden at this frame");
    d->AddText({x,bottom-2*em},grey,"Drag  Orbit    Middle  Pan    Wheel  Zoom    WASD  Move    P  Pixels    Esc  Track");
    if (s.length > 0 && width > 58*em)
        d->AddText({v->Pos.x+width-20*em,bottom-2*em},grey,"Space  Play / pause     Left / right  Step");
    if (s.length && width>em*48) {
        const ImU32 axes[] = {IM_COL32(246,125,125,255),IM_COL32(112,209,154,255),IM_COL32(112,170,255,255)};
        float right=v->Pos.x+width-1.3f*em;
        d->AddText({right-6.2f*em-ImGui::CalcTextSize("Position").x,top+em},grey,"Position");
        d->AddText({right-ImGui::CalcTextSize("Rotation").x,top+em},grey,"Rotation");
        for (int i=0; i<3; ++i) {
            char line[64];
            float y=top+(2.5f+i*1.35f)*em;
            SDL_snprintf(line,sizeof(line),"%c","XYZ"[i]);
            d->AddText({right-11.5f*em,y},axes[i],line);
            SDL_snprintf(line,sizeof(line),"%.0f",s.pose.position[i]*(i==1 ? -1 : 1));
            d->AddText({right-6.2f*em-ImGui::CalcTextSize(line).x,y},grey,line);
            SDL_snprintf(line,sizeof(line),"%+.1f deg",s.pose.rotation[i]);
            d->AddText({right-ImGui::CalcTextSize(line).x,y},grey,line);
        }
    }
    d->PopClipRect();
    if (!ImGui::IsWindowHovered(ImGuiHoveredFlags_AnyWindow) && !ImGui::IsAnyItemActive() &&
        !ImGui::IsPopupOpen(nullptr,ImGuiPopupFlags_AnyPopupId)) {
        auto &io = ImGui::GetIO();
        s.zoom=SDL_clamp(s.zoom*SDL_powf(1.13f,io.MouseWheel),.2f,8.f);
        if (ImGui::IsMouseDragging(ImGuiMouseButton_Middle) && f.width > 0 && f.height > 0) {
            // Drag the image in screen space, including after orbiting or zooming.
            double dx = -io.MouseDelta.x*s.panScale*f.columns/(width*f.width);
            double dy = -io.MouseDelta.y*s.panScale*f.lines/(height*f.height);
            double ca = SDL_cos(s.yaw), sa = SDL_sin(s.yaw), cb = SDL_cos(s.pitch), sb = SDL_sin(s.pitch);
            s.offset[0] += ca*dx - sa*sb*dy;
            s.offset[1] += cb*dy;
            s.offset[2] -= sa*dx + ca*sb*dy;
        } else if ((!f.pixels && ImGui::IsMouseDragging(0)) || ImGui::IsMouseDragging(1)) {
            s.yaw -= io.MouseDelta.x*.008f;
            s.pitch = SDL_clamp(s.pitch+io.MouseDelta.y*.008f,-1.56f,1.56f);
        }
    }
}

static void FlightCourseInfo(const PortFlight &f, float em, ImVec4 accent)
{
    ImGui::TextColored(accent,"%.16s",f.name);
    if (ImGui::IsItemHovered()) {
        ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
        ImGui::SetTooltip("Track information");
    }
    if (ImGui::IsItemClicked()) ImGui::OpenPopup("##course-info");
    ImGui::SetNextWindowPos({ImGui::GetItemRectMin().x, ImGui::GetItemRectMax().y + 1.1f*em});
    if (!ImGui::BeginPopup("##course-info")) return;
    ImGui::TextColored(accent, "%.16s", f.name);
    ImGui::SameLine(0,em);
    ImGui::TextDisabled("%s", f.source);
    if (f.description && *f.description) {
        ImGui::PushTextWrapPos(em * 24);
        ImGui::TextUnformatted(f.description);
        ImGui::PopTextWrapPos();
    }
    ImGui::Separator();
    if (ImGui::BeginTable("##facts", 2, ImGuiTableFlags_SizingFixedFit)) {
        auto row = [](const char *label) {
            ImGui::TableNextColumn();
            ImGui::TextDisabled("%s", label);
            ImGui::TableNextColumn();
        };
        if (f.modelId) { row("Model"); ImGui::TextUnformatted(f.modelId); }
        row("Main loop"); ImGui::Text("%.0f units", f.length);
        row("Height range"); ImGui::Text("%.0f units", f.high-f.low);
        row("Road"); ImGui::Text("%d sections", f.count);
        row("Geometry"); ImGui::Text("%d vertices, %d faces", f.vertices, f.faces);
        row("Track tiles"); ImGui::Text("%d boost, %d weapon, %d pit", f.speedPads, f.weaponPads, f.pits);
        row("Scenery"); ImGui::Text("%d objects, %d sprites", f.objects, f.sprites);
        row("Animation"); ImGui::Text("%d clips", f.clipCount);
        for (int i=0; i<f.gates; ++i) {
            row(i ? "" : "Time gates");
            ImGui::Text("Section %03d    +%d s", f.gateSection[i], f.gateSeconds[i]);
        }
        ImGui::EndTable();
    }
    ImGui::EndPopup();
}

static int VisibleHit(const FrameCapHit *hits, int count, const uint8_t *rgb)
{
    // The GPU clips and subdivides some packets. Prefer an opaque write
    // matching the readback, then the nearest surviving triangle.
    int selected = -1;
    for (int i=0; i<count; ++i) {
        const FrameCapHit &hit = hits[i];
        if (hit.skipped || hit.transparent || !hit.alpha) continue;
        auto matches = [rgb](const FrameCapHit &h) {
            return h.alpha >= 254 && SDL_fabsf(h.r-rgb[0]) < 1 &&
                   SDL_fabsf(h.g-rgb[1]) < 1 && SDL_fabsf(h.b-rgb[2]) < 1;
        };
        if (selected >= 0) {
            const FrameCapHit &best = hits[selected];
            if (matches(hit) != matches(best)) {
                if (!matches(hit)) continue;
            } else if (best.depth && (!hit.depth || hit.depth > best.depth)) continue;
        }
        selected=i;
    }
    return selected;
}

static void FlightPixels(PortFlight &f, const ImGuiViewport *v, float em, ImVec4 accent)
{
    const FrameCapFrame *frame = FrameCapInspection();
    int &pinX = f.pinX, &pinY = f.pinY;
    static int oldWidth, oldHeight;
    static const char *model;
    static char chosen[48];
    if (!f.pixels || !frame || !f.columns || !f.lines || !f.width || !f.height) {
        pinX = -1;
        return;
    }
    if (model != f.studio.model || oldWidth != frame->pictureW || oldHeight != frame->pictureH) pinX = -1;
    model = f.studio.model;
    oldWidth = frame->pictureW;
    oldHeight = frame->pictureH;
    const float sx = v->Size.x * f.width / f.columns, sy = v->Size.y * f.height / f.lines;
    const float left = v->Pos.x + v->Size.x*(f.pictureX + f.width*.5f) - 160*sx;
    const float top = v->Pos.y + v->Size.y*f.pictureY;
    const int w = frame->pictureW, h = frame->pictureH, scale = frame->pictureScale;
    // SDL hides and locks the pointer during a free-camera drag.
    const ImVec2 m = SDL_GetWindowRelativeMouseMode(window) ?
        ImVec2(v->Pos.x+v->Size.x*.5f,v->Pos.y+v->Size.y*.5f) : ImGui::GetMousePos();
    bool valid = ImGui::IsMousePosValid(&m);
    const int x = valid ? (int)SDL_floorf(((m.x-left)/sx - frame->pictureX)*scale) : -1;
    const int y = valid ? (int)SDL_floorf((m.y-top)/sy*scale) : -1;
    const ImU32 marker = IM_COL32(255,75,170,255);
    ImDrawList *d = ImGui::GetBackgroundDrawList();
    if (model && ImGui::IsMouseReleased(ImGuiMouseButton_Right) &&
        ImGui::GetIO().MouseDragMaxDistanceSqr[ImGuiMouseButton_Right] < 9) pinX = -1;
    bool click = x>=0 && x<w && y>=0 && y<h && !ImGui::GetIO().WantCaptureMouse &&
                 !ImGui::IsWindowHovered(ImGuiHoveredFlags_AnyWindow) && ImGui::IsMouseClicked(0);
    if (click) {
        pinX = x;
        pinY = y;
        chosen[0] = 0;
    }
    float lensLeft = v->Pos.x, lensRight = v->Pos.x + v->Size.x;
    if (pinX >= 0) {
        uint8_t rgb[4];
        GpuViewerSample(pinX,pinY,1,rgb);
        FrameCapHit hits[256];
        int count = FrameCapInspectPixel(pinX,pinY,hits,IM_ARRAYSIZE(hits));
        int selected = VisibleHit(hits,count,rgb);
        if (*chosen) {
            for (int i=0; i<count; i++)
                if (!SDL_strcmp(chosen,frame->prims[hits[i].prim].tag)) { selected=i; break; }
        }
        if (click && SDL_getenv("WIPEOUT_TRACK_EVENTS") && selected>=0)
            fprintf(stderr, "pixel-selection %s\n",frame->prims[hits[selected].prim].tag);
        float cx = left + (frame->pictureX + (pinX+.5f)/scale)*sx;
        float cy = top + (pinY+.5f)/scale*sy;
        d->AddCircle({cx,cy}, em*.48f, marker, 16, 2);
        float room = v->Size.x - (!f.hidden && !model && f.inspector ? em*17.5f : 0);
        float width = SDL_min(room*.47f, em*24);
        float side = cx < v->Pos.x + room*.5f ? room-width-em : em;
        if (side > em) lensRight = v->Pos.x + side;
        else lensLeft = v->Pos.x + side + width;
        ImGui::SetNextWindowPos({v->Pos.x+side,v->Pos.y+(f.hidden ? em : 3.6f*em)});
        ImGui::SetNextWindowSizeConstraints({width,0},{width,v->Size.y-em*2});
        ImGui::Begin("##pixel-writes", nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_AlwaysAutoResize |
                     ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoMove);
        ImGui::TextColored(accent,"Pixel %d, %d",pinX+frame->pictureX*scale,pinY);
        ImGui::SameLine(0,em);
        ImGui::Text("RGB %d  %d  %d",rgb[0],rgb[1],rgb[2]);
        ImGui::Separator();
        ImGui::TextDisabled("Draw order    %d%s hits", count, count == IM_ARRAYSIZE(hits) ? "+" : "");
        ImGui::BeginChild("##hits",{0, em*SDL_clamp(count*1.45f,2.f,9.f)});
        for (int i=0; i<count; ++i) {
            const FrameCapPrim *p = &frame->prims[hits[i].prim];
            char name[32], label[144];
            SDL_snprintf(label,sizeof(label),"#%u   %s   %s",p->serial,p->tag,PrimName(p,name,sizeof(name)));
            ImGui::PushID(i);
            if (hits[i].transparent || hits[i].skipped) ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
            if (ImGui::Selectable(label, selected==i)) {
                selected=i;
                SDL_strlcpy(chosen,p->tag,sizeof(chosen));
            }
            if (hits[i].transparent || hits[i].skipped) ImGui::PopStyleColor();
            ImGui::PopID();
        }
        ImGui::EndChild();
        if (selected >= 0) {
            const FrameCapHit *hit = &hits[selected];
            const FrameCapPrim *p = &frame->prims[hit->prim];
            char why[1024];
            Explain(p,hit,why,sizeof(why));
            if (p->draw.textured) ImGui::Text("UV %.1f, %.1f    Page %d, %d",hit->u,hit->v,p->draw.pageX,p->draw.pageY);
            ImGui::TextWrapped("RGB %.0f  %.0f  %.0f   %s",hit->r,hit->g,hit->b,why);
            if (p->kind == FRAMECAP_POLYGON) {
                ImVec2 points[3];
                for (int i=0; i<3; ++i) {
                    const GpuVertex &q=p->v[hit->triangle+i];
                    points[i]={left+(q.x-frame->areaX)*sx,top+(q.y-frame->areaY)*sy};
                }
                d->AddTriangle(points[0],points[1],points[2],marker,1.5f);
            }
        }
        ImGui::Separator();
        ImGui::TextDisabled("Right click  Clear     P / Esc  Back");

        ImGui::End();
    }
    if (x<0 || y<0 || x>=w || y>=h || ImGui::IsWindowHovered(ImGuiHoveredFlags_AnyWindow) ||
        ImGui::IsAnyItemActive() || ImGui::IsPopupOpen(nullptr,ImGuiPopupFlags_AnyPopup)) return;
    ImGui::SetMouseCursor(ImGuiMouseCursor_None);
    ImDrawList *cursor = ImGui::GetForegroundDrawList();
    const float radius = em*.47f;
    for (int pass=0; pass<2; pass++) {
        ImU32 ink = pass ? IM_COL32_WHITE : IM_COL32_BLACK;
        cursor->AddCircle(m,radius,ink,24,pass ? 1.4f : 3.5f);
        cursor->AddLine({m.x+radius*.7f,m.y+radius*.7f},{m.x+radius*1.6f,m.y+radius*1.6f},ink,pass ? 2.f : 4.f);
    }
    cursor->AddCircleFilled(m,1.6f,marker);
    // Read only the swatch, at the current rendering resolution.
    uint8_t patch[15*15*4];
    int ox = SDL_clamp(x-7,0,w-15), oy = SDL_clamp(y-7,0,h-15);
    GpuViewerSample(ox,oy,15,patch);
    // Relative mode hides the OS cursor. Place the lens by the reticle
    // even if the backend reports an invalid or stale pointer position.
    const float step=SDL_floorf(em*.9f);
    const float lensWidth=SDL_max(15*step,ImGui::CalcTextSize("Pixel -9999, 9999    RGB 255  255  255").x)+2*em;
    const float lensHeight=15*step+5*em;
    // Keep the pinned draw list and transport controls readable.
    const float below = f.hidden ? 0 : model && f.studio.length ? SDL_min(em*12,v->Size.y*.34f) : em*5;
    const bool roomLeft = m.x-em-lensWidth >= lensLeft;
    const bool roomRight = m.x+em+lensWidth <= lensRight;
    const float tx = roomRight || (!roomLeft && m.x < (lensLeft+lensRight)*.5f)
        ? m.x+em : m.x-em-lensWidth;
    const float ty = SDL_max(v->Pos.y, SDL_min(m.y+em, v->Pos.y+v->Size.y-below-lensHeight));
    ImGui::SetNextWindowPos({SDL_clamp(tx,v->Pos.x,SDL_max(v->Pos.x,v->Pos.x+v->Size.x-lensWidth)),ty});
    ImGui::BeginTooltip();
    ImVec2 start=ImGui::GetCursorScreenPos();
    ImDrawList *glass=ImGui::GetWindowDrawList();
    for (int j=0; j<15; ++j) for (int i=0; i<15; ++i) {
        const uint8_t *c=patch + 4*(SDL_clamp(y-oy+j-7,0,14)*15+SDL_clamp(x-ox+i-7,0,14));
        glass->AddRectFilled({start.x+i*step,start.y+j*step},{start.x+(i+1)*step,start.y+(j+1)*step},IM_COL32(c[0],c[1],c[2],255));
    }
    glass->AddRect({start.x+7*step,start.y+7*step},{start.x+8*step,start.y+8*step},marker,0,2.f);
    ImGui::Dummy({15*step,15*step});
    const uint8_t *rgb=patch+4*((y-oy)*15+x-ox);
    ImGui::Text("Pixel %d, %d    RGB %d  %d  %d",x+frame->pictureX*scale,y,rgb[0],rgb[1],rgb[2]);
    ImGui::TextDisabled("Click  Inspect     P / Esc  Back");
    ImGui::EndTooltip();
}

static void FlightViewport(void)
{
    PortFlight &f = portFlight;
    const ImGuiViewport *v = ImGui::GetMainViewport();
    ImGui::PushFont(viewportFont, SDL_min(15.f, v->Size.x/(50*ImGui::GetIO().FontGlobalScale)));
    const ImVec4 accent(.41f, .72f, 1.f, 1), muted(.60f, .65f, .71f, 1);
    const float em = ImGui::GetFontSize(), bar = SDL_ceilf(em * 2.9f), width = v->Size.x;
    const ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
        ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoScrollWithMouse;
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(.85f*em, .58f*em));
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(.6f*em, .32f*em));
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, .2f*em);
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(.065f,.075f,.09f,.97f));
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(.16f,.18f,.21f,1));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(.24f,.27f,.31f,1));
    ImGui::PushStyleColor(ImGuiCol_FrameBg, ImVec4(.12f,.14f,.17f,1));
    ImGui::PushStyleColor(ImGuiCol_SliderGrab, ImVec4(.21f,.43f,.68f,1));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize,0);
    ImGui::PushStyleColor(ImGuiCol_CheckMark,accent);
    ImGui::PushStyleColor(ImGuiCol_TextDisabled,muted);
    if (f.hidden || f.studio.model) {
        if (!f.hidden) FlightStudioView(f,v,em,bar,flags,muted);
        FlightPixels(f,v,em,accent);
        ImGui::PopStyleColor(7);
        ImGui::PopStyleVar(5);
        ImGui::PopFont();
        return;
    }
    ImGui::SetNextWindowPos(v->Pos);
    ImGui::SetNextWindowSize(ImVec2(width, bar));
    ImGui::Begin("##circuit-camera", nullptr, flags);
    ImGui::AlignTextToFramePadding();
    if (width > em*44) {
        FlightCourseInfo(f,em,accent);
        ImGui::SameLine(0,em);
    }
    if (f.clipCount || f.selected.hit.model) {
        if (ImGui::Button(f.selected.hit.sky ? "Skybox" : "Animation")) f.studio.request = f.selected.hit.model ?
            f.selected.hit.model : f.clips[0].model;
        if (ImGui::IsItemHovered()) ImGui::SetTooltip(f.selected.hit.sky ? "Look inside the skybox    O" : "Open the animation workspace    O");
    }
    if (f.run.count) {
        ImGui::SameLine(0,em*.55f);
        if (ImGui::Button(f.run.active ? "Stop run" : "Run")) PortFlightToggleRun();
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Follow the circuit from the start line    R");
    }
    if (ImGui::GetItemRectMax().x + em < v->Pos.x + width - em*35) {
        ImGui::SameLine(width - em*35);
        if (ImGui::Button(f.frozen ? "Resume" : "Freeze", {em*5.4f,0})) f.frozen = !f.frozen;
        if (ImGui::IsItemHovered()) ImGui::SetTooltip(f.run.active ? "Pause or resume the run and scenery    Space" : "Pause or resume scenery    Space");
    }
    ImGui::SameLine(width - em*29);
    FlightLayers(f, em, accent);
    ImGui::SameLine();
    if (f.inspector) ImGui::PushStyleColor(ImGuiCol_Text, accent);
    bool toggle = ImGui::Button("Inspector");
    if (f.inspector) ImGui::PopStyleColor();
    if (toggle) f.inspector = !f.inspector;
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Show or hide the inspector    I");
    ImGui::SameLine();
    // Let the speed slider absorb platform font differences.
    const char *destination = f.paused ? "Pause menu" : f.results ? "Results" : "Play";
    const float returnWidth = SDL_max(em*4.6f, ImGui::CalcTextSize(destination).x + 2*ImGui::GetStyle().FramePadding.x);
    const float trailing = ImGui::CalcTextSize("Home").x + ImGui::CalcTextSize("H").x +
                           4*ImGui::GetStyle().FramePadding.x + 3*ImGui::GetStyle().ItemSpacing.x + returnWidth;
    ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - trailing);
    if (f.run.active)
        ImGui::SliderFloat("##run-speed", &f.run.speed, .25f, 3, "%.2fx", ImGuiSliderFlags_NoInput);
    else
        ImGui::SliderFloat("##speed", &f.speed, .1f, 12, "%.1fx", ImGuiSliderFlags_Logarithmic | ImGuiSliderFlags_NoInput);
    if (ImGui::IsItemHovered()) ImGui::SetTooltip(f.run.active ? "Run speed" : "Movement speed    Shift to boost");
    ImGui::SameLine();
    if (ImGui::Button("Home")) f.seek = FLIGHT_HOME;
    ImGui::SameLine();
    if (ImGui::Button("H")) f.hidden = 1;
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("H  /  show or hide viewport tools");
    ImGui::SameLine();
    ImGui::PushStyleColor(ImGuiCol_Button, accent);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(.62f,.82f,1,1));
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(.03f,.07f,.08f,1));
    if (ImGui::Button(destination, ImVec2(returnWidth,0))) f.request = 0;
    ImGui::PopStyleColor(3);
    ImGui::End();
    const float footer = SDL_ceilf(bar*1.65f);
    if (f.inspector) {
        const float panel = SDL_ceilf(em*17.5f);
        ImGui::SetNextWindowPos(ImVec2(v->Pos.x + width - panel, v->Pos.y + bar));
        ImGui::SetNextWindowSize(ImVec2(panel, v->Size.y - bar - footer));
        ImGui::Begin("##circuit-inspector", nullptr, flags);
        FlightInspector(f, em, accent, muted);
        ImGui::End();
    }
    ImGui::SetNextWindowPos(ImVec2(v->Pos.x,v->Pos.y + v->Size.y - footer));
    ImGui::SetNextWindowSize(ImVec2(width,footer));
    ImGui::Begin("##circuit-section", nullptr, flags);
    ImGui::AlignTextToFramePadding();
    if (f.run.active) {
        FlightRun &r = f.run;
        if (ImGui::Button("Restart")) r.restart = 1;
        ImGui::SameLine();
        ImGui::TextColored(accent, "LAP %02d", r.lap);
        ImGui::SameLine();
        float progress = r.length ? (float)(100*r.distance/r.length) : 0;
        ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - em*(r.hasFork ? 18 : 8));
        if (ImGui::SliderFloat("##travel", &progress, 0, 100, "%.1f%%", ImGuiSliderFlags_NoInput))
            r.distance = r.length*progress/100.;
        r.scrubbing = ImGui::IsItemActive();
        ImGui::SameLine();
        ImGui::Text("Section %03d", f.section);
        if (r.hasFork) {
            ImGui::SameLine();
            bool alternate = r.requested;
            if (ImGui::Checkbox("Alt. route", &alternate)) r.requested = alternate;
        }
        ImGui::TextColored(muted, "Space  Pause / resume    Right drag  Look    F  Face forward    WASD  Fly freely    R  Stop run");
    } else {
        ImGui::TextColored(muted,"SECTION");
        ImGui::SameLine();
        int section = f.section;
        ImGui::SetNextItemWidth(width > em*48 ? width - em*32 : width - em*7);
        if (ImGui::SliderInt("##section", &section, 0, f.count-1, "%03d", ImGuiSliderFlags_NoInput)) f.seek = section;
        if (width > em*48) {
            ImGui::SameLine(); ImGui::TextColored(ImVec4(1,.48f,.43f,1),"X"); ImGui::SameLine(); ImGui::Text("%7.0f",f.x);
            ImGui::SameLine(); ImGui::TextColored(accent,"Y"); ImGui::SameLine(); ImGui::Text("%7.0f",-f.y);
            ImGui::SameLine(); ImGui::TextColored(ImVec4(.42f,.68f,1,1),"Z"); ImGui::SameLine(); ImGui::Text("%7.0f",f.z);
        }
        ImGui::TextColored(muted, "O  Isolate    Right drag  Look    WASD  Move    Q/E  Lift    Space  Freeze    P  Pixels    Enter  %s", destination);
    }
    ImGui::End();
    FlightPicking(f, v, em, accent);
    FlightPixels(f,v,em,accent);
    ImGui::PopStyleColor(7);
    ImGui::PopStyleVar(5);
    ImGui::PopFont();
}

extern "C" void DebugUiRender(void)
{
    if (!ready) {
        return;
    }
    Rates();
    if (!consoleOpen && !portFlight.active && !portSettings.showFps && !RecorderNoteWanted() && !TouchShown() && !PortUpdateAvailable()) {
        return;
    }
    int width, height;
    SDL_GetWindowSizeInPixels(window, &width, &height);
    FitToWindow();
#ifndef __EMSCRIPTEN__
    UpdateNoticeNavigation();
#endif
    RenderImGuiNewFrame();
    ImGui_ImplSDL3_NewFrame();
    ImGui::NewFrame();
    if (portFlight.active && !consoleOpen) {
        if (!portFlight.hidden || portFlight.pixels) FlightViewport();
    } else if (portSettings.showFps) {
        FpsOverlay();
    }
    if (RecorderNoteWanted()) {
        RecorderNote();
    }
    if (consoleOpen) {
        Console();
    }
    TouchDraw();
#ifndef __EMSCRIPTEN__
    UpdateNotice();
#endif
    ImGui::Render();

    RenderImGuiDraw(ImGui::GetDrawData());
}
