// The debug console and track viewer share the SDL and ImGui context.
// Only WIPEOUT_DEBUG_UI enables these overlays in hidden test runs.
#include <SDL3/SDL.h>
#include "render/state.h"
#include "render/imgui.h"

#include <stdio.h>
#include <initializer_list>
#include <string.h>

#include "imgui.h"
#include "imgui_internal.h"
#include "backends/imgui_impl_sdl3.h"

extern "C" {
#include "debug_ui.h"
#include "flight.h"
#include "discimage.h"
#include "folder.h"
#include "mobile.h"
#include "touch.h"
#include "hdtex.h"
#include "link.h"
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
#include "trackdata.h"
#include "psx/framecap.h"
#include "psx/disc.h"
#include "psx/gpu.h"
#include "psx/psx_io.h"
}

static SDL_Window *window;
static ImGuiStyle baseStyle; /* the style at a scale of 1 (FitToWindow) */
static bool ready, consoleOpen;
static ImFont *consoleFont, *letterFont;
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
static bool showRecorder; // Tab opens the Recorder page
static int replaysAtStart; // portSettings.recordReplays as the game read it at its start
// the frame viewer's pixel, in the console's columns and rows (left of 0 and beyond 319: widescreen's sides)
static bool picked;
static int pickX, pickY;
static bool testHover; // tests: where the pointer is taken to be over the picture
static int testHoverX, testHoverY;
static uint64_t recordingStopped; // when a RECORD_WITH_TAB recording stopped: the overlay says so a while

// the rates, over the last second
static uint64_t rateStart, presents, swapsAtStart;
static float presentRate, gameRate;
static float frameTimes[120];
static int frameTimeNext;
static uint64_t lastPresent;

// The console and the viewer are drawn as the game's own menus are: its indigo field, petrol bands, white keylines,
// a burgundy cursor and gold for what is chosen.
static const ImU32 field = IM_COL32(0,0,48,255), raised = IM_COL32(4,14,78,255), petrol = IM_COL32(0,48,88,255),
    burgundy = IM_COL32(88,0,40,255), burgundyLit = IM_COL32(136,8,62,255), keyline = IM_COL32(248,248,248,255),
    steel = IM_COL32(156,176,198,255);
static const ImVec4 gold(.957f,.706f,.157f,1), steelText(.612f,.690f,.776f,1), alarm(1,.47f,.36f,1);

static void Palette(ImGuiStyle &s)
{
    auto colour = [&](ImU32 c, std::initializer_list<ImGuiCol> uses) {
        for (ImGuiCol use : uses) s.Colors[use] = ImGui::ColorConvertU32ToFloat4(c);
    };
    colour(keyline, {ImGuiCol_Text});
    colour(steel, {ImGuiCol_TextDisabled, ImGuiCol_ScrollbarGrabHovered, ImGuiCol_ScrollbarGrabActive});
    colour(field, {ImGuiCol_WindowBg, ImGuiCol_ChildBg, ImGuiCol_PopupBg, ImGuiCol_ScrollbarBg});
    colour(raised, {ImGuiCol_Button, ImGuiCol_FrameBg, ImGuiCol_TableRowBgAlt});
    colour(petrol, {ImGuiCol_TitleBg, ImGuiCol_TitleBgActive, ImGuiCol_TitleBgCollapsed, ImGuiCol_TableHeaderBg});
    colour(burgundy, {ImGuiCol_ButtonHovered, ImGuiCol_FrameBgHovered, ImGuiCol_Header, ImGuiCol_HeaderHovered,
                      ImGuiCol_TextSelectedBg});
    colour(burgundyLit, {ImGuiCol_ButtonActive, ImGuiCol_FrameBgActive, ImGuiCol_HeaderActive});
    colour(IM_COL32(84,112,148,255), {ImGuiCol_Border, ImGuiCol_Separator, ImGuiCol_ScrollbarGrab, ImGuiCol_TableBorderLight,
                                    ImGuiCol_TableBorderStrong});
    colour(IM_COL32(0,0,16,160), {ImGuiCol_ModalWindowDimBg});
    colour(IM_COL32(176,20,84,255), {ImGuiCol_SliderGrab}); // (the value is written over it, in white)
    colour(IM_COL32(208,36,104,255), {ImGuiCol_SliderGrabActive});
    for (ImGuiCol use : {ImGuiCol_CheckMark, ImGuiCol_SeparatorHovered,
                         ImGuiCol_SeparatorActive, ImGuiCol_PlotHistogram, ImGuiCol_NavCursor}) s.Colors[use] = gold;
    s.WindowBorderSize = s.FrameBorderSize = s.PopupBorderSize = 1;
    s.WindowRounding = s.FrameRounding = s.PopupRounding = s.GrabRounding = s.ScrollbarRounding = 0;
}

static void LoadFont(ImGuiIO &io)
{
    // Saira's figures have widths of their own. Readouts change every frame, so its digits come from a second source
    // that gives each the same room.
    static const ImWchar digits[] = {'0', '9', 0}, others[] = {1, '0' - 1, '9' + 1, 0xFFFF, 0};
    ImFontConfig text;
    text.FontDataOwnedByAtlas = false;
    text.GlyphExcludeRanges = digits;
    text.ExtraSizeScale = 1.2f; // (its lines are tall for its letters)
    void *data = const_cast<unsigned char *>(portFonts[0].data);
    int size = (int)portFonts[0].size;
    consoleFont = io.Fonts->AddFontFromMemoryTTF(data, size, 16, &text);
    ImFontConfig figures;
    figures.FontDataOwnedByAtlas = false;
    figures.MergeMode = true;
    figures.GlyphExcludeRanges = others;
    figures.ExtraSizeScale = text.ExtraSizeScale;
    figures.GlyphMinAdvanceX = figures.GlyphMaxAdvanceX = 7.0f;
    io.Fonts->AddFontFromMemoryTTF(data, size, 16, &figures);
    // The system's typeface has the letters of other scripts, for the names of folders and songs.
    for (const char *path : {"/System/Library/Fonts/Supplemental/Arial Unicode.ttf", "/System/Library/Fonts/Supplemental/Arial.ttf",
                             "C:/Windows/Fonts/segoeui.ttf", "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf"}) {
        if (SDL_GetPathInfo(path, nullptr)) {
            ImFontConfig merge;
            merge.MergeMode = true;
            io.Fonts->AddFontFromFileTTF(path, 16, &merge);
            break;
        }
    }
    io.FontDefault = consoleFont;
    ImFontConfig letters;
    letters.FontDataOwnedByAtlas = false;
    letters.OversampleH = letters.OversampleV = 1; // (Letters places each on whole pixels)
    letterFont = io.Fonts->AddFontFromMemoryTTF(const_cast<unsigned char *>(portLettering[0].data), (int)portLettering[0].size,
                                                16, &letters);
}

extern "C" void DebugUiInit(SDL_Window *w, void *context)
{
    window = w;
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO &io = ImGui::GetIO();
    LoadFont(io);
    io.IniFilename = nullptr; // the console keeps no layout file
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    ImGui::StyleColorsDark();
    ImGuiStyle &style = ImGui::GetStyle();
    Palette(style);
    baseStyle = style;
    ImGui_ImplSDL3_InitForOther(w);
    ImGui_ImplSDL3_SetGamepadMode(ImGui_ImplSDL3_GamepadMode_AutoAll);
    RenderImGuiInit();
    SDL_strlcpy(saveDirEdit, portSettings.saveDir, sizeof(saveDirEdit));
    SDL_strlcpy(discDirEdit, portSettings.discDir, sizeof(discDirEdit));
    SDL_strlcpy(originalEdit, portSettings.originalPath, sizeof(originalEdit));
    SDL_strlcpy(discEdit, portSettings.discPath[0] ? portSettings.discPath : (portConfig.discGiven ? portConfig.discGiven : ""),
                sizeof(discEdit));
    replaysAtStart = portSettings.recordReplays;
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

// Pages and lists scroll as far as the system's own do. Dear ImGui goes five lines for each whole step of the wheel,
// and SDL on a Mac counts a step for every 10 points of a trackpad: eight times too far.
static void ScrollEvent(const SDL_Event *event)
{
#ifdef SDL_PLATFORM_MACOS
    if (event->type == SDL_EVENT_MOUSE_WHEEL) {
        static uint64_t smoothAt; // (a trackpad's steps come in fractions, a wheel's whole)
        const float y = event->wheel.y;
        if (SDL_fabsf(y - SDL_roundf(y)) > .001f) smoothAt = event->wheel.timestamp;
        const bool smooth = smoothAt && event->wheel.timestamp - smoothAt < 500 * SDL_NS_PER_MS;
        // (whole points only: what is less than one waits for the next event, or the page would round it away)
        static float rest;
        const float points = (smooth ? 10.f : 40.f), lines = 5 * 16 * ImGui::GetIO().FontGlobalScale;
        rest = (rest * y < 0 ? 0 : rest) + y * points;
        SDL_Event scaled = *event;
        scaled.wheel.x *= points / lines;
        scaled.wheel.y = SDL_truncf(rest) / lines;
        rest -= SDL_truncf(rest);
        ImGui_ImplSDL3_ProcessEvent(&scaled);
        return;
    }
#endif
    ImGui_ImplSDL3_ProcessEvent(event);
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
            if (ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopup)) ScrollEvent(event);
            else ImGui_ImplSDL3_ProcessEvent(event);
            if (event->type == SDL_EVENT_KEY_DOWN && (ImGui::GetIO().WantTextInput ||
                (event->key.scancode == SDL_SCANCODE_ESCAPE && ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopup)))) return 1;
        }
        return 0;
    }
    ScrollEvent(event);
    if (consoleOpen && !PortUpdateAvailable() && event->type == SDL_EVENT_KEY_DOWN &&
        event->key.scancode == SDL_SCANCODE_ESCAPE && !event->key.repeat && !ImGui::IsAnyItemActive() &&
        !ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopup)) {
        consoleOpen = false;
        return 1;
    }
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

// Console widgets use the current type size so the label column can collapse
// on a phone without changing the layout of the viewer or the game overlays.
static void DisabledWrapped(const char *text);

// ---- the game's lettering, redrawn as outlines (tools/gen_lettering.py) ----
// The font's copy of a letter fitted to a height in pixels, or 0. (tools/gen_lettering.py: FITTED, fitted_code)
static ImWchar FittedLetter(int pixels, int c)
{
    if (pixels < 6 || pixels > 40 || c < 0x20 || c >= 0x60) return 0;
    const ImWchar code = (ImWchar)(0xE000 + (pixels - 6) * 64 + c - 0x20);
    return letterFont->IsGlyphInFont(code) ? code : 0;
}

// What the font lacks is as wide as a space.
static ImWchar Letter(char c, int pixels = 0)
{
    const int upper = SDL_toupper((unsigned char)c);
    if (!letterFont->IsGlyphInFont(upper)) return ' ';
    const ImWchar fitted = FittedLetter(pixels, upper);
    return fitted ? fitted : upper;
}

static float LettersWidth(ImFontBaked *baked, const char *text)
{
    float width = 0;
    for (; *text; ++text) width += baked->GetCharAdvance(Letter(*text));
    return width;
}

// Text `height` points tall and no wider than `room`, centred on the line at `y`. Lines that belong together are
// given the widest of them as `widest`, and come out one size. The letters are drawn at a whole number of the
// display's pixels, one the font is fitted to when that is near, and each is placed on whole pixels.
static void Letters(ImDrawList *draw, float x, float y, float height, float room, const ImVec4 &colour,
                    const char *text, const char *widest = nullptr)
{
    const ImU32 ink = ImGui::GetColorU32(colour);
    const float density = SDL_max(ImGui::GetIO().DisplayFramebufferScale.x, .1f);
    const float across = LettersWidth(letterFont->GetFontBaked(64, 1), widest ? widest : text) / 64;
    const int most = (int)SDL_clamp(SDL_floorf(room * density / SDL_max(across, 1.f)), 4.f, 256.f);
    int pixels = SDL_clamp((int)SDL_roundf(height * density), 4, most);
    for (int step : {0, -1, 1})
        if (pixels + step <= most && FittedLetter(pixels + step, 'H')) {
            pixels += step;
            break;
        }
    ImFontBaked *baked = letterFont->GetFontBaked((float)pixels, 1);
    const float top = SDL_roundf(y * density - pixels * .5f);
    float at = SDL_roundf(x * density);
    for (; *text; ++text) {
        const ImFontGlyph *glyph = baked->FindGlyph(Letter(*text, pixels));
        const float left = SDL_roundf(at);
        if (glyph->Visible)
            draw->AddImage(letterFont->OwnerAtlas->TexRef, ImVec2((left + glyph->X0) / density, (top + glyph->Y0) / density),
                           ImVec2((left + glyph->X1) / density, (top + glyph->Y1) / density),
                           ImVec2(glyph->U0, glyph->V0), ImVec2(glyph->U1, glyph->V1), ink);
        at += glyph->AdvanceX;
    }
}

// The menus' white line: a whole number of the display's pixels.
static float Keyline(void)
{
    const float density = SDL_max(ImGui::GetIO().DisplayFramebufferScale.x, .1f);
    return SDL_max(1.f, SDL_roundf(ImGui::GetFontSize() * .1f * density)) / density;
}

// A part that folds away, on a petrol band like the headings'.
static bool Fold(const char *title)
{
    ImGui::PushStyleColor(ImGuiCol_Header, petrol);
    const bool open = ImGui::CollapsingHeader(title);
    ImGui::PopStyleColor();
    return open;
}

// The room below the last line of a page.
static float PageFoot(void)
{
    return .6f * ImGui::GetFontSize();
}

// What is left of the page for a pane that reaches its foot (any taller and the page would scroll).
static float PaneHeight(void)
{
    return ImGui::GetContentRegionAvail().y - ImGui::GetStyle().ItemSpacing.y - PageFoot();
}

// A heading: the petrol band between white lines that runs across the game's menus, the width of the page.
static void Section(const char *title)
{
    const float em = ImGui::GetFontSize(), line = Keyline(), h = 1.35f * em;
    if (ImGui::GetCursorPosY() > 1) ImGui::Dummy(ImVec2(0, .55f * em));
    const float x = ImGui::GetCursorScreenPos().x, y = SDL_roundf(ImGui::GetCursorScreenPos().y);
    const ImVec2 a = ImGui::GetWindowPos();
    ImVec2 size = ImGui::GetWindowSize();
    if (ImGui::GetScrollMaxY() > 0) size.x -= ImGui::GetStyle().ScrollbarSize;
    ImDrawList *draw = ImGui::GetWindowDrawList();
    draw->PushClipRect(a, ImVec2(a.x + size.x, a.y + size.y));
    draw->AddRectFilled(ImVec2(a.x, y - line), ImVec2(a.x + size.x, y + h + line), keyline);
    draw->AddRectFilled(ImVec2(a.x, y), ImVec2(a.x + size.x, y + h), petrol);
    Letters(draw, x, y + h * .5f, .6f * em, size.x - (x - a.x), ImVec4(1,1,1,1), title);
    draw->PopClipRect();
    ImGui::Dummy(ImVec2(0, h + .3f * em));
}

static void Hint(const char *tip)
{
    if (tip && ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort | ImGuiHoveredFlags_AllowWhenDisabled)) {
        const float em = ImGui::GetFontSize();
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(.72f * em, .5f * em));
        ImGui::BeginTooltip();
        ImGui::PushTextWrapPos(em * 23);
        ImGui::TextUnformatted(tip);
        ImGui::PopTextWrapPos();
        ImGui::EndTooltip();
        ImGui::PopStyleVar();
    }
}

static float settingColumn; // where the last setting's control stands: its notes go under it

static void Setting(const char *name, const char *tip = nullptr)
{
    float em = ImGui::GetFontSize(), w = ImGui::GetContentRegionAvail().x;
    float column = SDL_min(16.f * em, w * .49f);
    float x = ImGui::GetCursorPosX();
    bool inlineRow = w >= 25 * em && ImGui::CalcTextSize(name).x + em <= column;
    if (inlineRow) ImGui::AlignTextToFramePadding();
    ImGui::TextWrapped("%s", name);
    Hint(tip);
    if (inlineRow) ImGui::SameLine(x + column);
    settingColumn = inlineRow ? x + column : x;
    ImGui::SetNextItemWidth(SDL_min(21 * em, ImGui::GetContentRegionAvail().x));
}

// Two buttons side by side, the one in force in gold on a band, as the menus have it. Each answers for itself: the
// other lights up under the pointer and a click takes it; the one in force has nothing to do.
static float PairWidth(const char *const (&words)[2])
{
    return 2 * SDL_max(2.7f * ImGui::GetFontSize(), SDL_max(ImGui::CalcTextSize(words[0]).x, ImGui::CalcTextSize(words[1]).x) +
                                                        2 * ImGui::GetStyle().FramePadding.x);
}

static bool Pair(const char *id, const char *const (&words)[2], int chosen)
{
    const float em = ImGui::GetFontSize(), h = ImGui::GetFrameHeight(), half = PairWidth(words) * .5f;
    const ImVec2 a = ImGui::GetCursorScreenPos(), b(a.x + 2 * half, a.y + h);
    ImDrawList *draw = ImGui::GetWindowDrawList();
    bool changed = false;
    draw->AddRectFilled(a, b, raised);
    draw->AddRectFilled(ImVec2(a.x + chosen * half, a.y), ImVec2(a.x + (chosen + 1) * half, b.y), petrol);
    ImGui::PushID(id);
    for (int i = 0; i < 2; ++i) {
        const ImVec2 from(a.x + i * half, a.y), to(from.x + half, b.y);
        if (i) ImGui::SameLine(0, 0);
        if (ImGui::InvisibleButton(words[i], ImVec2(half, h), ImGuiButtonFlags_EnableNav) && i != chosen) changed = true;
        const bool lit = i != chosen && ImGui::IsItemHovered();
        if (lit) draw->AddRectFilled(from, to, ImGui::GetColorU32(ImGuiCol_ButtonHovered));
        draw->AddText(ImVec2(from.x + (half - ImGui::CalcTextSize(words[i]).x) * .5f, a.y + (h - em) * .5f),
                      i == chosen ? ImGui::GetColorU32(gold) : lit ? keyline : steel, words[i]);
    }
    ImGui::PopID();
    draw->AddRect(a, b, ImGui::GetColorU32(ImGuiCol_Border));
    return changed;
}

// A setting that is on or off. The tip is the name's alone: over the buttons it would cover one.
static bool Switch(const char *name, bool on, const char *tip = nullptr)
{
    static const char *const words[] = {"On", "Off"};
    const float em = ImGui::GetFontSize(), w = ImGui::GetContentRegionAvail().x, left = ImGui::GetCursorPosX();
    const float x = SDL_min(SDL_min(w * .49f, 16 * em), w - PairWidth(words));
    const bool stacked = ImGui::CalcTextSize(name).x + em > x;
    if (!stacked) ImGui::AlignTextToFramePadding();
    ImGui::TextWrapped("%s", name);
    Hint(tip);
    if (!stacked) ImGui::SameLine(left + x);
    settingColumn = stacked ? left : left + x;
    return Pair(name, words, on ? 0 : 1);
}

// A line about the setting above.
static void Note(const ImVec4 &colour, const char *format, ...)
{
    va_list args;

    ImGui::SetCursorPosX(settingColumn);
    ImGui::PushStyleColor(ImGuiCol_Text, colour);
    va_start(args, format);
    ImGui::TextWrappedV(format, args);
    va_end(args);
    ImGui::PopStyleColor();
}

// The lists that drop down: a line is lit from edge to edge, as the sidebar's are, its words under the value above.
static bool BeginDropdown(const char *id, const char *value, ImGuiComboFlags flags = 0)
{
    // (Dear ImGui pads a list's sides as much as the frame: none for both, so the value is written here)
    const ImVec2 pad = ImGui::GetStyle().FramePadding, at = ImGui::GetCursorScreenPos();
    const float right = at.x + ImGui::CalcItemWidth() - ImGui::GetFrameHeight();
    ImDrawList *draw = ImGui::GetWindowDrawList();
    // (in whole pixels: Dear ImGui cuts a list's height to them, and gives it a scrollbar for the fraction lost)
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, SDL_roundf(.6f * ImGui::GetFontSize())));
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(0, pad.y));
    // (a long list scrolls in the room under its box, not over it)
    const float under = ImGui::GetMainViewport()->WorkSize.y - (at.y + ImGui::GetFrameHeight()) - pad.y;
    if ((flags & ImGuiComboFlags_HeightLargest) && under > 10 * ImGui::GetFontSize())
        ImGui::SetNextWindowSizeConstraints(ImVec2(0, 0), ImVec2(FLT_MAX, under));
    const bool open = ImGui::BeginCombo(id, nullptr, flags);
    ImGui::PopStyleVar(2);
    const ImVec4 clip(at.x, at.y, right, at.y + 4 * ImGui::GetFontSize());
    draw->AddText(nullptr, 0, ImVec2(at.x + pad.x, at.y + pad.y), ImGui::GetColorU32(ImGuiCol_Text), value, nullptr, 0, &clip);
    return open;
}

static bool Option(const char *label, bool selected, float indent = 0)
{
    const float pad = ImGui::GetStyle().FramePadding.x;
    const ImVec2 p = ImGui::GetCursorScreenPos(), text = ImGui::CalcTextSize(label);
    ImGui::PushID(label);
    // (the one in force is gold on a band, as a Pair's is; the one under the pointer or the keyboard is lit)
    // (laid out as wide as its words: a list that took its rows for as wide as itself would open too wide and shrink)
    const bool chosen = ImGui::Selectable("##option", false, ImGuiSelectableFlags_SpanAvailWidth,
                                          ImVec2(text.x + indent + 2 * pad, 0));
    ImDrawList *draw = ImGui::GetWindowDrawList();
    if (selected && !ImGui::IsItemHovered())
        draw->AddRectFilled(ImGui::GetItemRectMin(), ImGui::GetItemRectMax(), petrol);
    ImGui::PopID();
    draw->AddText(ImVec2(p.x + pad + indent, p.y), selected ? ImGui::GetColorU32(gold) : ImGui::GetColorU32(ImGuiCol_Text), label);
    return chosen;
}

static bool Dropdown(const char *id, int *choice, const char *const *items, int count)
{
    bool changed = false;
    if (BeginDropdown(id, *choice >= 0 && *choice < count ? items[*choice] : "")) {
        for (int i = 0; i < count; ++i) {
            ImGui::PushID(i);
            if (Option(items[i], i == *choice) && i != *choice) {
                *choice = i;
                changed = true;
            }
            if (i == *choice) ImGui::SetItemDefaultFocus();
            ImGui::PopID();
        }
        ImGui::EndCombo();
    }
    return changed;
}

static bool Toggle(const char *name, int &setting, bool inverted = false, const char *tip = nullptr)
{
    if (!Switch(name, (setting != 0) != inverted, tip)) return false;
    setting = !setting;
    Changed();
    return true;
}

static bool Primary(const char *label)
{
    ImGui::PushStyleColor(ImGuiCol_Button, burgundy);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, burgundyLit);
    ImGui::PushStyleColor(ImGuiCol_Border, keyline);
    bool clicked = ImGui::Button(label);
    ImGui::PopStyleColor(3);
    return clicked;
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
        ImGui::Text("Recorded %.1f s    Press ~ to inspect", RecordedSeconds());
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
    } else if (p->draw.semi == 5) {
        n += SDL_snprintf(out + n, size - n, "blended by corner opacity; ");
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

// A primitive in the Recorder's list: what it is, and what Explain has to say.
static void HitWords(const FrameCapPrim *p, const FrameCapHit *h, char *source, size_t sourceSize, char *notes, size_t notesSize)
{
    char name[48];
    SDL_snprintf(source, sourceSize, "%s  %s", p->tag[0] ? p->tag : "(untagged)", PrimName(p, name, sizeof(name)));
    Explain(p, h, notes, notesSize);
    const size_t n = SDL_strlen(notes);
    if (n > 2) notes[n - 2] = 0; // (its last "; ")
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

// The frame recorder's settings, and the viewer of the frames it holds. False when the viewer fills the page.
static bool FrameRecorder(void)
{
    static const char *const modes[] = {"Off", "Last 3 seconds", "Manual recording"};
    static int shownGeneration = -1;
    int mode = FrameCapMode();
    Section("Capture");
    float ui = ImGui::GetIO().FontGlobalScale;
    const ImVec4 note = gold;

    Setting("Capture mode");
    if (Dropdown("##capture", &mode, modes, IM_ARRAYSIZE(modes))) {
        portSettings.recordFrames = mode;
        FrameCapClear();
        Changed();
    }
    if (mode == RECORD_OFF) {
        frameShown = -1;
        Section("Using Tab");
        ImGui::TextUnformatted("Last 3 seconds");
        DisabledWrapped("Keep a rolling buffer. Press Tab to freeze the game and inspect the frames, then Tab again to resume.");
        ImGui::Spacing();
        ImGui::TextUnformatted("Manual recording");
        DisabledWrapped("Press Tab to start and stop a recording while the game keeps running.");
        return true;
    }
    int rate = portSettings.recordRate ? portSettings.recordRate : 60;
    Setting("Capture limit");
    if (ImGui::SliderInt("##capture-rate", &rate, 30, 240, "%d FPS")) {
        portSettings.recordRate = rate;
        FrameCapClear();
        Changed();
    }
    bool rolling = mode == RECORD_LAST_SECONDS;
    const char *action = rolling ? (FrameCapFrozen() ? "Resume game" : "Freeze frames")
                                 : (FrameCapTaking() ? "Stop recording" : "Start recording");
    if (Primary(action)) DebugUiTab();
    ImGui::SameLine();
    ImGui::TextDisabled("Tab");
    int total = FrameCapFrameCount();
    if (FrameCapTaking()) {
        if (ImGui::GetContentRegionAvail().x > 26*ImGui::GetFontSize()) ImGui::SameLine();
        ImGui::TextColored(note, "Recording   %d frames", total);
    } else if (!rolling && FrameCapViewable()) {
        if (ImGui::GetContentRegionAvail().x > 23*ImGui::GetFontSize()) ImGui::SameLine();
        if (ImGui::Button("Save recording")) FrameCapSave();
    }
    if (FrameCapSavedDir()) {
        if (ImGui::GetContentRegionAvail().x > 40 * ImGui::GetFontSize()) ImGui::SameLine();
        if (ImGui::Button("Open saved frames")) OpenFolder(FrameCapSavedDir());
        Hint(FrameCapSavedDir());
    }
    // a recording holding still, or one being made (its frames come in as the game goes on)
    bool live = FrameCapTaking();
    if (!FrameCapViewable() && !(live && total > 0)) {
        frameShown = -1;
        return true;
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
        return true;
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
    Hint("Step with comma and period");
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

    if (FrameCapPictureSkipped(frameShown))
        TextWrappedColored(note, "Preview skipped because recording was busy. Frame inspection data is available.");
    // the room for the picture (below this line) and the pixel's primitives
    ImVec2 room(ImGui::GetContentRegionAvail().x, PaneHeight() - ImGui::GetFrameHeightWithSpacing());
    const bool inlineDescription = room.x > 39 * ImGui::GetFontSize();
    if (!inlineDescription) room.y -= ImGui::GetTextLineHeightWithSpacing();
    // Leave enough width for both the preview and the wrapped inspector.
    bool beside = room.x >= 36 * ImGui::GetFontSize();
    room.y = SDL_max(room.y, (beside ? 150 : 260) * ui);
    int picturePixelsW = 0, picturePixelsH = 0;
    const uint8_t *picture = f->shown ? FrameCapPicture(frameShown, &picturePixelsW, &picturePixelsH) : nullptr;
    bool hasPicture = picture != nullptr;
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
    if (inlineDescription) {
        ImGui::SameLine(labelAt + ImGui::CalcTextSize("32.0x (fits)").x + ImGui::GetStyle().ItemSpacing.x * 2);
    }
    if (f->between > 0.0f) {
        ImGui::TextWrapped("Frames %llu / %llu  (%.0f%%)    %d primitives",
                    (unsigned long long)f->gameFrame - 1, (unsigned long long)f->gameFrame, f->between * 100.0f, f->count);
    } else {
        ImGui::TextWrapped("Frame %llu    %d primitives    %s", (unsigned long long)f->gameFrame, f->count,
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
        const float border = .5f * ImGui::GetFontSize();
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(border, border));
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
        ImGui::PopStyleVar();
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
    const float em = ImGui::GetFontSize();
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(.8f * em, .7f * em));
    ImGui::BeginChild("##pixel", ImVec2(0, SDL_max(9 * em, PaneHeight())),
                      ImGuiChildFlags_AlwaysUseWindowPadding);
    ImGui::PopStyleVar();
    if (!picked) {
        ImGui::TextColored(gold, "Pixel inspector");
        DisabledWrapped("Click a pixel in the frame to see what drew it. Middle-click to clear the selection.");
        DisabledWrapped("Use comma and period to step through frames.");
    } else {
        ImGui::TextColored(gold, "Pixel %d, %d", pickX, pickY);
        ImGui::SameLine();
        ImGui::TextDisabled("%d %s", hitCount, hitCount == 1 ? "primitive" : "primitives");
        Hint("Topmost first. Select a primitive for details.");
    }
    // each primitive as tall as its words; the list as tall as they need, short of the details below it
    static float sourceWidth;
    const ImGuiStyle &style = ImGui::GetStyle();
    float rows[IM_ARRAYSIZE(hits)], listHeight = 0;
    for (int k = 0; picked && k < hitCount; k++) {
        char source[96], notes[256];
        const float wrap = sourceWidth > 0 ? sourceWidth : 20 * em;
        HitWords(&f->prims[hits[k].prim], &hits[k], source, sizeof(source), notes, sizeof(notes));
        rows[k] = ImGui::CalcTextSize(source, nullptr, false, wrap).y;
        if (notes[0]) rows[k] += style.ItemSpacing.y + ImGui::CalcTextSize(notes, nullptr, false, wrap).y;
        listHeight += rows[k] + 2 * style.CellPadding.y;
    }
    const float details = 4 * ImGui::GetTextLineHeightWithSpacing() + ImGui::GetFrameHeightWithSpacing();
    const float most = SDL_max(9 * em, ImGui::GetContentRegionAvail().y - details);
    if (picked && hitCount > 0 && ImGui::BeginTable("hits", 3, ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY,
                                                   ImVec2(-1, SDL_min(SDL_ceilf(listHeight) + 1, most)))) {
        ImGui::TableSetupColumn("#", ImGuiTableColumnFlags_WidthFixed, 3.3f * em);
        ImGui::TableSetupColumn("Source", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableSetupColumn("RGB", ImGuiTableColumnFlags_WidthFixed, 2 * em);
        for (int k = hitCount - 1; k >= 0; k--) {
            const FrameCapHit *h = &hits[k];
            const FrameCapPrim *p = &f->prims[h->prim];
            char label[32], source[96], notes[256];
            HitWords(p, h, source, sizeof(source), notes, sizeof(notes));
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            SDL_snprintf(label, sizeof(label), "%u##hit%d", p->serial, k);
            if (ImGui::Selectable(label, pickHit == k, ImGuiSelectableFlags_SpanAllColumns, ImVec2(0, rows[k]))) {
                pickHit = k;
            }
            ImGui::TableNextColumn();
            sourceWidth = ImGui::GetContentRegionAvail().x;
            ImGui::TextWrapped("%s", source);
            if (notes[0]) DisabledWrapped(notes);
            ImGui::TableNextColumn();
            ImVec2 at = ImGui::GetCursorScreenPos();
            ImGui::GetWindowDrawList()->AddRectFilled(
                at, ImVec2(at.x + 1.8f*em, at.y + em),
                ImGui::GetColorU32(ImVec4(h->r / 255.0f, h->g / 255.0f, h->b / 255.0f, 1.0f)), .15f*em);
        }
        ImGui::EndTable();
    }
    if (picked && pickHit >= 0 && pickHit < hitCount) {
        const FrameCapHit *h = &hits[pickHit];
        const FrameCapPrim *p = &f->prims[h->prim];
        ImGui::TextWrapped("Packet %02x at %llx    Triangle %d", p->code, (unsigned long long)p->address, h->triangle);
        ImGui::Text("RGB   %.0f, %.0f, %.0f", h->r, h->g, h->b);
        if (p->draw.textured) {
            ImGui::TextWrapped("Texture %d, %d (%s)    Palette %d, %d", p->draw.pageX, p->draw.pageY,
                               p->draw.depth == 0 ? "4-bit" : p->draw.depth == 1 ? "8-bit" : "15-bit",
                               p->draw.clutX, p->draw.clutY);
            ImGui::TextWrapped("UV %.1f, %.1f    Texel %04x", h->u, h->v, h->texel & 0xFFFF);
        }
        if (p->kind != FRAMECAP_FILL && Fold("Vertices")) {
            for (int i = 0; i < p->count; i++) {
                const GpuVertex *v = &p->v[i];
                ImGui::TextColored(gold, "Corner %d", i);
                ImGui::TextWrapped("Packet %d, %d    Drawn %.1f, %.1f", p->ix[i], p->iy[i],
                                   v->x - f->offsetX, v->y - f->offsetY);
                ImGui::TextWrapped("Depth %.0f    UV %.0f, %.0f", v->w, v->u, v->v);
                ImGui::TextWrapped("RGBA %d, %d, %d, %d", v->r, v->g, v->b, v->a);
            }
        }
    }
    ImGui::EndChild();
    return false;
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
    ImGuiStyle &style = ImGui::GetStyle(); // (scaling rounds a line's width down to nothing)
    style.WindowBorderSize = style.FrameBorderSize = style.PopupBorderSize = 1;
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
    n64Picker = {nullptr, false, PICK_N64, false, ""}, musicPicker, savesPicker, discsPicker, cardPicker = {nullptr, false, PICK_CARD, false, ""};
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
    if (ImGui::Button("Cancel") || ImGui::IsKeyPressed(ImGuiKey_Escape)) {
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

// A path as short as the room asks: the home folder as ~, then without its first folders.
static void ShortPath(const char *path, float room, char *out, size_t size)
{
    const char *home = SDL_GetUserFolder(SDL_FOLDER_HOME);
    size_t length = home ? strlen(home) : 0;
    char whole[1200];

    while (length > 1 && (home[length - 1] == '/' || home[length - 1] == '\\')) --length;
    if (length > 1 && !strncmp(path, home, length) && (path[length] == '/' || path[length] == '\\')) {
        SDL_snprintf(whole, sizeof(whole), "~%s", path + length);
    } else {
        SDL_strlcpy(whole, path, sizeof(whole));
    }
    length = strlen(whole);
    while (length > 2 && (whole[length - 1] == '/' || whole[length - 1] == '\\')) whole[--length] = 0;
    SDL_strlcpy(out, whole, size);
    for (const char *rest = whole; ImGui::CalcTextSize(out).x > room && *rest;) {
        const char *next = strpbrk(rest + 1, "/\\");
        if (next) rest = next;
        else SDL_StepUTF8(&rest, nullptr);
        SDL_snprintf(out, size, "...%s", rest);
    }
}

// A setting that is a file or a folder, on one row: its path (typed or chosen), then what can be done with it.
struct PathRow {
    const char *name, *tip;
    char *edit;                 // the path (1024 bytes), or nullptr for a folder that is only shown
    void (*apply)(const char *);
    char *message;              // what applying it said, or nullptr
    Picker *picker;
    const char *file, *folder;  // what can be chosen, as a list of two says it
    const char *empty;          // the field with no path in it
    const char *reset;          // the button that empties it
    const char *open;           // the folder a button shows
};

static void PathSetting(const PathRow &row)
{
    const ImGuiStyle &style = ImGui::GetStyle();
    const float em = ImGui::GetFontSize(), gap = .4f * em;
    static ImGuiID editing;
    static char before[1024];
    char text[1200];
#ifdef __EMSCRIPTEN__
    const bool choose = false;
#else
    const bool choose = row.edit && (row.file || row.folder);
#endif
    const bool reset = row.reset && row.edit[0];
    Setting(row.name, row.tip);
    ImGui::PushID(row.name);
    float buttons = 0;
    for (const char *word : {choose ? "Choose" : nullptr, reset ? row.reset : nullptr, row.open ? "Open" : nullptr})
        if (word) buttons += gap + ImGui::CalcTextSize(word).x + 2 * style.FramePadding.x;
    const float room = SDL_min(ImGui::GetContentRegionAvail().x, 46 * em);
    const bool beside = room - buttons >= 9 * em;
    const float field = beside ? room - buttons : room, left = ImGui::GetCursorPosX();
    if (row.edit) {
        // at rest it shows the end of a long path; the whole of it to type in
        const ImGuiID id = ImGui::GetID("##path");
        const bool resting = editing != id && row.edit[0];
        ShortPath(row.empty, field - 2 * style.FramePadding.x, text, sizeof(text));
        ImGui::SetNextItemWidth(field);
        if (resting) ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0,0,0,0));
        const bool enter = ImGui::InputTextWithHint("##path", text, row.edit, 1024, ImGuiInputTextFlags_EnterReturnsTrue);
        if (resting) ImGui::PopStyleColor();
        if (ImGui::IsItemActivated()) {
            editing = id;
            SDL_strlcpy(before, row.edit, sizeof(before));
        }
        const bool left_ = ImGui::IsItemDeactivatedAfterEdit() && strcmp(before, row.edit);
        if (ImGui::IsItemDeactivated()) editing = 0;
        if (resting) {
            const ImVec2 at = ImGui::GetItemRectMin();
            ShortPath(row.edit, field - 2 * style.FramePadding.x, text, sizeof(text));
            ImGui::GetWindowDrawList()->AddText(ImVec2(at.x + style.FramePadding.x, at.y + style.FramePadding.y),
                                                ImGui::GetColorU32(ImGuiCol_Text), text);
            Hint(row.edit);
        }
        if (enter || left_) {
            char path[1024];
            SDL_strlcpy(path, row.edit, sizeof(path));
            row.apply(path);
        }
    } else {
        ShortPath(row.open, field, text, sizeof(text));
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(text);
        Hint(row.open);
    }
    float x = left + (beside ? field : -gap);
    auto button = [&](const char *word) {
        if (beside || x >= left) ImGui::SameLine(x + gap);
        else ImGui::SetCursorPosX(left);
        const bool pressed = ImGui::Button(word);
        x = SDL_max(x, left - gap) + gap + ImGui::GetItemRectSize().x;
        return pressed;
    };
    if (choose) {
        const char *from = row.edit[0] ? row.edit : row.open ? row.open : "";
        if (button("Choose")) {
            if (row.file && row.folder) ImGui::OpenPopup("##choose");
            else PickerOpen(row.picker, !row.file, from);
        }
        ImGui::SetNextWindowPos(ImGui::GetItemRectMax(), 0, ImVec2(1, 0));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, .6f * em));
        const bool list = ImGui::BeginPopup("##choose");
        ImGui::PopStyleVar();
        if (list) {
            if (Option(row.file, false)) PickerOpen(row.picker, false, from);
            if (Option(row.folder, false)) PickerOpen(row.picker, true, from);
            ImGui::EndPopup();
        }
    }
    if (reset && button(row.reset)) {
        row.edit[0] = 0;
        row.apply("");
        if (row.message) row.message[0] = 0;
    }
    if (row.open) {
        if (button("Open") && SDL_CreateDirectory(row.open)) OpenFolder(row.open);
    }
    ImGui::PopID();
}

// The replays of whole sessions (trace.c): the game reads the setting once, as it starts.
static void SessionReplays(void)
{
    Section("Session replays");
    Toggle("Record every session", portSettings.recordReplays);
    if (portSettings.recordReplays != replaysAtStart) Note(gold, "Used from the next time you start the game.");
    Note(steelText, "Saves your inputs and timing for playback with tools/replay.sh.");
    if (PortRecordDir()) PathSetting({"Replays", nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, PortRecordDir()});
}

static void RecorderTab(void)
{
    if (FrameRecorder()) SessionReplays();
}

static void TouchControls(void)
{
    static const char *const modes[] = {"Automatic", "On", "Off"};
    int mode = SDL_clamp(portSettings.touchControls, 0, 2);
    int size = portSettings.touchSize > 0 ? portSettings.touchSize : 100;
    int opacity = portSettings.touchOpacity > 0 ? portSettings.touchOpacity : 60;

    Setting("Visibility", "Touch the left side to steer and the right side for race controls. The top buttons open pause and the console.");
    if (Dropdown("##touch", &mode, modes, IM_ARRAYSIZE(modes))) {
        portSettings.touchControls = mode;
        Changed();
    }
    ImGui::BeginDisabled(mode == TOUCH_OFF);
    Setting("Size");
    if (ImGui::SliderInt("##touchSize", &size, 50, 200, "%d%%")) {
        portSettings.touchSize = size;
    }
    if (ImGui::IsItemDeactivatedAfterEdit()) {
        Changed();
    }
    Setting("Opacity");
    if (ImGui::SliderInt("##touchOpacity", &opacity, 10, 100, "%d%%")) {
        portSettings.touchOpacity = opacity;
    }
    if (ImGui::IsItemDeactivatedAfterEdit()) {
        Changed();
    }
    ImGui::EndDisabled();
    if (mode == TOUCH_AUTO) Note(steelText, "Touch the screen to show controls. Use a keyboard or gamepad to hide them.");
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

    if (!path[0]) { // (there is always one)
        path = portSettings.discPath[0] ? portSettings.discPath : portConfig.discGiven ? portConfig.discGiven : "";
        SDL_strlcpy(discEdit, path, sizeof(discEdit));
        return;
    }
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
        ImGui::SetCursorPosX(settingColumn);
        ImGui::ProgressBar(PortArchiveProgress() / 1000.0f, ImVec2(SDL_min(ImGui::GetContentRegionAvail().x, 21 * ImGui::GetFontSize()), 0), label);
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
    Section("Game disc");
    PathSetting({"Disc", "Wipeout XL or WipEout 2097: a PlayStation, Saturn or PC disc image, an archive of one, or a folder of the PC version's data.",
                 discEdit, UseDisc, discMessage, &discPicker, "Disc image or archive...", "PC data folder...", portConfig.discGiven ? portConfig.discGiven : "None chosen", nullptr, nullptr});
    Note(gold, "Playing %s",
                       PortSaturnDisc() ? PortSaturnTitle()
                       : PortPcData()   ? PortPcTitle()
                       : PortRegionEurope() ? "WipEout 2097 (Europe)" : "Wipeout XL (USA)");
    UnpackProgress(UNPACK_XL);
    if (discMessage[0]) {
        Note(alarm, "%s", discMessage);
    }
    if (portSettings.discPath[0] && portConfig.discGiven && strcmp(portSettings.discPath, portConfig.discGiven) != 0) {
        const char *next = strrchr(portSettings.discPath, '/');
        Note(gold, "Next start: %s", next && next[1] ? next + 1 : portSettings.discPath);
#ifdef PORT_MOBILE
        Note(steelText, "Close the game and open it again to play it."); /* (an app cannot start itself again) */
#else
        ImGui::SetCursorPosX(settingColumn);
        if (Primary("Restart with this disc")) {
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
    int tracks = PortOriginalFoundCount();
    if (!originalEdit[0] && !ImGui::IsAnyItemActive() && PortOriginalSource()[0]) {
        SDL_strlcpy(originalEdit, PortOriginalSource(), sizeof(originalEdit));
    }
    PathSetting({"Wipeout", "The PlayStation original's 14 tracks, for Racing Class: its disc image, or its WIPEOUT data folder.",
                 originalEdit, UseOriginal, originalMessage, &originalPicker, "Disc image or archive...", "Data folder...", "None chosen", "Clear", nullptr});
    if (tracks > 0) {
        Note(gold, tracks < 14 ? "%d of its 14 tracks" : "%d tracks", tracks);
    } else if (originalMessage[0]) {
        Note(alarm, "%s", originalMessage); /* (why nothing was found) */
    }
    UnpackProgress(UNPACK_ORIGINAL);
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
    int tracks = PortWipeout64TrackCount();
    if (!n64Edit[0] && !ImGui::IsAnyItemActive() && PortWipeout64Source()[0]) {
        SDL_strlcpy(n64Edit, PortWipeout64Source(), sizeof(n64Edit));
    }
    PathSetting({"Wipeout 64", "Its tracks, for Racing Class: a .z64, .n64 or .v64 cartridge image.",
                 n64Edit, UseWipeout64, n64Message, &n64Picker, "Cartridge image...", nullptr, "None chosen", "Clear", nullptr});
    if (tracks > 0) {
        Note(gold, "%d tracks", tracks);
    } else if (n64Message[0]) {
        Note(alarm, "%s", n64Message);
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
    if (!musicEdit[0] && !ImGui::IsAnyItemActive() && PortMusicFolder()[0]) {
        SDL_strlcpy(musicEdit, PortMusicFolder(), sizeof(musicEdit));
    }
    if (Toggle("Custom music", portSettings.customMusic)) PortMusicSettingsChanged();
    if (Toggle("Shuffle", portSettings.musicShuffle)) PortMusicSettingsChanged();
    PathSetting({"Music folder", nullptr, musicEdit, UseMusic, musicMessage, &musicPicker, nullptr, "Folder...", "None chosen", "Clear", nullptr});
    if (PortMusicCount() > 0) {
        Note(gold, "%d songs", PortMusicCount());
        const char *playing = PortMusicPlaying();
        if (playing[0]) {
            Setting("Now playing");
            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted(playing);
            ImGui::SetCursorPosX(settingColumn);
            if (ImGui::Button("Next song")) PortMusicSkip();
        }
    } else if (musicMessage[0]) {
        Note(alarm, "%s", musicMessage);
    } else {
        Note(steelText, "MP3, FLAC, Ogg Vorbis or WAV files, in place of the disc's soundtrack.");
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
    Section("Memory cards");
    Toggle("Autosave", portSettings.noAutoSave);
    Note(steelText, "Saves over the active save. Load / Save in the game makes a new one or changes it.");
    Setting("Active save");
    ImGui::AlignTextToFramePadding();
    if (portSettings.saveSlot[0]) {
        ImGui::Text("%.8s on memory card %c", portSettings.saveSlot + 2, portSettings.saveSlot[0] == '0' ? '1' : '2');
    } else {
        ImGui::TextDisabled("None");
    }
    uint64_t when;
    int last = PortSavesLastWrite(&when);
    if (last > 0) {
        Note(steelText, "Saved %llu s ago", (unsigned long long)((SDL_GetTicks() - when) / 1000));
    } else if (last) {
        Note(alarm, "Could not save. Is the memory card full?");
    }
    // the game's own cards
    for (int port = 0; port < 2; port++) {
        char names[15][21], title[32];
        int sizes[15], count = PsxCardList(port, names, sizes), shown = 0;

        SDL_snprintf(title, sizeof(title), "Memory card %d", port + 1);
        Setting(title);
        for (int i = 0; i < count; i++) {
            if (strncmp(names[i], portEuropeCard ? "BESLES-00327" : "BASCUS-94351", 12)) { // (the game's saves: card.h)
                continue;
            }
            const char *name = names[i] + 12;
            bool inUse = portSettings.saveSlot[0] == '0' + port && !strncmp(portSettings.saveSlot + 2, name, 8);
            if (shown) ImGui::SetCursorPosX(settingColumn);
            ImGui::AlignTextToFramePadding();
            ImGui::Text("%-8s", name);
            ImGui::SameLine(settingColumn + 8 * ImGui::GetFontSize());
            if (inUse) {
                ImGui::TextColored(gold, "Active");
            } else {
                char label[48];
                SDL_snprintf(label, sizeof(label), "Load##%d-%d", port, i);
                if (ImGui::Button(label)) {
                    PortSavesUse(port, name);
                    SDL_snprintf(message, sizeof(message), "%s: the game loads it (in the menus).", name);
                }
            }
            shown++;
        }
        if (!shown) {
            ImGui::AlignTextToFramePadding();
            ImGui::TextDisabled("No XL saves");
        }
    }
    Section("Import saves");
    DisabledWrapped("Copies a save from another emulator or card to memory card 1 and loads it.");
#ifndef __EMSCRIPTEN__
    if (ImGui::Button("Choose file...")) {
        PickerOpen(&cardPicker, false, extra);
    }
    ImGui::SameLine();
#endif
    if (ImGui::Button("Scan again")) {
        scanned = false;
    }
    if (message[0]) {
        ImGui::TextWrapped("%s", message);
    }
    const FoundSave *saves = PortSavesFound();
    int count = PortSavesCount();
    if (!count) {
        ImGui::TextDisabled("None found.");
    }
    for (int i = 0; i < count; ++i) {
        const FoundSave &save = saves[i];
        ImGui::PushID(i);
        ImGui::Separator();
        const float side = ImGui::CalcTextSize("Import").x + 2 * ImGui::GetStyle().FramePadding.x;
        const float room = ImGui::GetContentRegionAvail().x - side - ImGui::GetFontSize(), left = ImGui::GetCursorPosX();
        const float top = ImGui::GetCursorPosY();
        char file[1200];
        ImGui::BeginGroup();
        ImGui::PushTextWrapPos(left + room);
        ImGui::Text("%s (%s)", save.name, save.region);
        ImGui::SameLine();
        ImGui::TextDisabled("%s, %s", save.program, save.format);
        ImGui::PopTextWrapPos();
        ShortPath(save.file, room, file, sizeof(file));
        ImGui::TextDisabled("%s", file);
        Hint(save.file);
        ImGui::EndGroup();
        const float bottom = ImGui::GetCursorPosY();
        ImGui::SetCursorPos(ImVec2(left + room + ImGui::GetFontSize(), top));
        if (ImGui::Button("Import")) PortSavesImport(i, message, sizeof(message));
        ImGui::SetCursorPosY(bottom);
        ImGui::PopID();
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
    Setting("Video standard");
    if (Dropdown("##standard", &standard, standards, IM_ARRAYSIZE(standards))) {
        portSettings.videoStandard = standard;
        Changed();
    }
    bool wanted = portSettings.videoStandard == VIDEO_PAL ||
                  (portSettings.videoStandard == VIDEO_BY_DISC && PortRegionEurope());
    if (wanted != (portPal != 0)) {
#if defined(PORT_MOBILE)
        Note(steelText, "From the game's next start.");
#elif defined(__EMSCRIPTEN__)
        Note(steelText, "Reload the page to use it.");
#else
        const char *disc = portConfig.discGiven ? portConfig.discGiven : portSettings.discPath;
        ImGui::SetCursorPosX(settingColumn);
        if (Primary("Restart to apply") && !PortRestart(disc)) {
            SDL_snprintf(standardMessage, sizeof(standardMessage), "The game could not be started again: %s", SDL_GetError());
        }
#endif
    }
    if (standardMessage[0]) {
        Note(alarm, "%s", standardMessage);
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
                     i == 1 ? " (PS1)" : "");
        items[i] = labels[i - 1];
    }
    Setting("Resolution");
    if (Dropdown("##resolution", &choice, items, SDL_min(count, 16) + 1)) {
        portSettings.renderScale = choice;
        Changed();
    }
    items[0] = "Off";
    int rendering = GpuScale();
    int downsample = PortDownsampleTarget(rendering, portSettings.downsample, portSettings.downsampleStyle);
    Setting("Downsample to", "Box filtering requires a target that divides the render scale evenly.");
    if (BeginDropdown("##target", items[downsample])) {
        for (int target = 0; target <= SDL_min(rendering, 16); target++) {
            if (target && portSettings.downsampleStyle == DOWNSAMPLE_BOX && rendering % target) continue;
            if (Option(items[target], downsample == target)) {
                portSettings.downsample = target;
                Changed();
            }
        }
        ImGui::EndCombo();
    }
    static const char *styles[] = {"Box", "Adaptive"};
    int style = portSettings.downsampleStyle;
    Setting("Downsampling filter", "Box averages whole pixel blocks for sharp edges. Adaptive preserves fine detail at the rendering resolution.");
    if (Dropdown("##filter", &style, styles, 2)) {
        portSettings.downsampleStyle = style;
        Changed();
    }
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
    if (!packEdit[0] && !ImGui::IsAnyItemActive() && portSettings.hdPackPath[0]) {
        SDL_strlcpy(packEdit, portSettings.hdPackPath, sizeof(packEdit));
    }
    Toggle("HD textures", portSettings.hdTextures);
    PathSetting({"Texture pack", "A DuckStation texture pack for SCUS-94351: its ZIP, or its folder.",
                 packEdit, UsePack, packMessage, &packPicker, "ZIP file...", "Folder...", "None chosen", "Clear", nullptr});
    if (HdTexCount() > 0) {
        Note(gold, "%d replacement textures", HdTexCount());
        if (HdTexAbout()[0]) Note(steelText, "%s", HdTexAbout());
    } else if (packMessage[0]) {
        Note(alarm, "%s", packMessage);
    } else if (portSettings.hdPackPath[0]) {
        if (!portSettings.hdTextures) Note(steelText, "Opened when HD textures are on.");
    } else {
        ImGui::SetCursorPosX(settingColumn);
        if (ImGui::Button("Download NR74W's pack")) {
            SDL_OpenURL("https://github.com/Yash-Singh1/wipeout-xl-rewrite/raw/main/texture-packs/"
                        "WipEout%202097-XL%20-%20DuckStation%20Pack%20(2026-04-18).zip");
        }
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

// A guest's name comes in the menus' capitals. (Its number stays in them: ALTIMA VII.)
static void CourseName(int course, char (&name)[48])
{
    SDL_strlcpy(name, PortFlightCourseName(course), sizeof(name));
    if (course < 8) return;
    for (char *word = name; *word;) {
        const size_t length = strcspn(word, " -");
        if (strspn(word, "IVX") < length)
            for (size_t i = 1; i < length; ++i) word[i] = (char)SDL_tolower((unsigned char)word[i]);
        word += length + (word[length] != 0);
    }
}

// Two courses one after the other can be one circuit in two classes (the original Wipeout's): the list has it once.
static bool SameCircuit(int course, int other)
{
    return course >= 0 && other >= 0 && course < PortFlightCourseCount() && other < PortFlightCourseCount() &&
           !strcmp(PortFlightCourseGame(course), PortFlightCourseGame(other)) &&
           !strcmp(PortFlightCourseName(course), PortFlightCourseName(other));
}

static void TrackViewerTab(void)
{
    static int chosen = -1, current = -1;
    PortFlight &f = portFlight;
    const float em = ImGui::GetFontSize();
    const bool loaded = f.available || f.active;
    const int count = PortFlightCourseCount();
    if (current != PortFlightCourse()) chosen = current = PortFlightCourse();
    chosen = SDL_clamp(chosen, 0, count - 1);

    Section("Open a track");
    char name[48];
    CourseName(chosen, name);
    const float button = ImGui::CalcTextSize("Open in viewer").x + 2 * ImGui::GetStyle().FramePadding.x;
    const float room = ImGui::GetContentRegionAvail().x;
    const bool beside = room > button + 14 * em;
    const int first = SameCircuit(chosen - 1, chosen) ? chosen - 1 : chosen;
    const bool two = SameCircuit(first, first + 1);
    const char *const classes[] = {PortFlightCourseClass(first), PortFlightCourseClass(two ? first + 1 : first)};
    const float gap = ImGui::GetStyle().ItemSpacing.x, pair = two ? PairWidth(classes) + gap : 0;
    ImGui::SetNextItemWidth((beside ? SDL_min(24 * em, room - button - em) : room) - pair);
    if (BeginDropdown("##track", name, ImGuiComboFlags_HeightLargest)) {
        const char *game = "";
        for (int i = 0; i < count; ++i) {
            if (SameCircuit(i - 1, i)) continue;
            if (strcmp(game, PortFlightCourseGame(i))) {
                if (i) ImGui::Dummy(ImVec2(0, .2f * em));
                game = PortFlightCourseGame(i);
                ImGui::SetCursorPosX(ImGui::GetStyle().FramePadding.x);
                ImGui::TextDisabled("%s", game);
            }
            CourseName(i, name);
            ImGui::PushID(i);
            if (Option(name, i == first, .8f * em) && i != first)
                chosen = i + (chosen > first && SameCircuit(i, i + 1)); // (in the class now chosen)
            if (i == first && ImGui::IsWindowAppearing()) ImGui::SetScrollHereY();
            ImGui::PopID();
        }
        ImGui::EndCombo();
    }
    if (two) {
        ImGui::SameLine();
        if (Pair("##class", classes, chosen - first)) chosen = first + first + 1 - chosen;
    }
    if (beside) ImGui::SameLine();
    const char *blocked = FrameCapFrozen() ? "The recorder has frozen the game. Press Tab to resume it."
                        : PortTracing()    ? "The viewer is off while the game is being traced."
                        : PortLinkRole()   ? "The viewer is for one player. Leave the two-player game first."
                                           : nullptr;
    ImGui::BeginDisabled(blocked != nullptr);
    if (Primary("Open in viewer")) {
        if (loaded && chosen == current) f.request = 1;
        else f.load = chosen + 1;
        f.hidden = 0;
        consoleOpen = false;
    }
    ImGui::EndDisabled();
    if (f.active) {
        if (ImGui::Button(f.paused ? "Return to pause menu" : f.results ? "Return to results" : "Return to race")) {
            f.request = 0;
            consoleOpen = false;
        }
    }
    if (blocked) TextWrappedColored(gold, "%s", blocked);
    else if (loaded && chosen != current) DisabledWrapped("The race in progress ends when this track loads.");
    else if (!loaded) DisabledWrapped("The track loads straight into the viewer. If you race on from there, times and medals are not kept.");
    Section("Free camera");
    if (ImGui::BeginTable("viewer-controls", 2, ImGuiTableFlags_SizingStretchProp)) {
        ImGui::TableSetupColumn("Key", ImGuiTableColumnFlags_WidthFixed, 6 * em);
        ImGui::TableSetupColumn("Action", ImGuiTableColumnFlags_WidthStretch);
        static const char *const controls[][2] = {
            {"F6", "Toggle the viewer from Racing Class, a race, the pause menu or results"},
            {"Right drag", "Look around"},
            {"WASD", "Fly around the track. Hold Shift to move faster"},
            {"Q / E", "Descend or rise"},
            {"Wheel", "Zoom in or out"},
            {"Click", "Inspect an object, then press O to open its model and animation"},
            {"R", "Start or stop a lap preview"},
            {"Space", "Freeze or resume motion"},
            {"P", "Inspect pixels with the magnifier"},
            {"Enter", "Return to the game"},
        };
        for (const auto &row : controls) {
            ImGui::TableNextColumn();
            ImGui::TextUnformatted(row[0]);
            ImGui::TableNextColumn();
            DisabledWrapped(row[1]);
        }
        ImGui::EndTable();
    }
}

static void PerformancePage()
{
    const float em = ImGui::GetFontSize();
    float worst = 0;
    for (float t : frameTimes) worst = SDL_max(worst, t);
    Section("Frame rate");
    if (ImGui::BeginTable("rates", 3)) {
        const char *labels[] = {"Display FPS", "Game FPS", "Worst frame"};
        float values[] = {presentRate, gameRate, worst};
        for (int i = 0; i < 3; ++i) {
            ImGui::TableNextColumn();
            ImGui::TextDisabled("%s", labels[i]);
            const bool measured = values[i] > 0 || (i == 1 && presentRate > 0);
            char value[24] = "0.0";
            if (measured) SDL_snprintf(value, sizeof(value), "%.1f%s", values[i], i == 2 ? " ms" : "");
            const ImVec2 at = ImGui::GetCursorScreenPos();
            Letters(ImGui::GetWindowDrawList(), at.x, at.y + .75f*em, 1.4f * em, ImGui::GetContentRegionAvail().x,
                    measured ? gold : steelText, value, "000.0 ms");
            ImGui::Dummy(ImVec2(0, 1.6f * em));
        }
        ImGui::EndTable();
    }
    Section("Frame time");
    ImVec2 p = ImGui::GetCursorScreenPos();
    float w = ImGui::GetContentRegionAvail().x, h = 10 * em;
    ImGui::Dummy(ImVec2(w, h));
    ImDrawList *draw = ImGui::GetWindowDrawList();
    draw->AddRectFilled(p, ImVec2(p.x+w, p.y+h), raised);
    draw->AddRect(p, ImVec2(p.x+w, p.y+h), ImGui::GetColorU32(ImGuiCol_Border));
    float scale = (h - 1.5f*em) / SDL_max(40.f, worst);
    auto y = [&](float t) { return p.y+h-.75f*em-t*scale; };
    for (int i = 0; i <= 2; ++i) {
        float line = y(i * (1000.f/60));
        if (i && y((i-1) * (1000.f/60)) - line < em) break;
        draw->AddLine(ImVec2(p.x+.6f*em,line), ImVec2(p.x+w-4.8f*em,line), ImGui::GetColorU32(ImGuiCol_Separator));
        draw->AddText(ImVec2(p.x+w-4.3f*em,line-.5f*em), ImGui::GetColorU32(ImGuiCol_TextDisabled),
                      i == 0 ? "0 ms" : i == 1 ? "16.7 ms" : "33.3 ms");
    }
    const int samples = IM_ARRAYSIZE(frameTimes);
    float start = p.x + .6f * em, step = (w - 5.4f * em) / (samples - 1);
    int hover = ImGui::IsItemHovered() && step > 0 ? (int)SDL_roundf((ImGui::GetMousePos().x - start) / step) : -1;
    ImVec2 prev;
    for (int i = 0; i < samples; ++i) {
        float t = frameTimes[(frameTimeNext+i) % samples];
        ImVec2 q(start + step*i, y(t));
        if (i && t && prev.y != y(0)) draw->AddLine(prev, q, ImGui::GetColorU32(gold), .12f*em);
        if (i == hover && t) {
            draw->AddLine(ImVec2(q.x,p.y), ImVec2(q.x,p.y+h), ImGui::GetColorU32(ImGuiCol_TextDisabled));
            draw->AddCircleFilled(q, .24f*em, ImGui::GetColorU32(gold));
            ImGui::SetTooltip("%.2f ms", t);
        }
        prev = q;
    }
    ImGui::TextDisabled("Last %d display frames", IM_ARRAYSIZE(frameTimes));
    Section("Display");
    Toggle("Show FPS in game", portSettings.showFps);
    Setting("Game timing");
    ImGui::AlignTextToFramePadding();
    ImGui::Text("%s  /  %d FPS", portPal ? "PAL" : "NTSC", portPal ? 25 : 30);
    Setting("Video fields");
    ImGui::AlignTextToFramePadding();
    ImGui::Text("%llu", (unsigned long long)PsxFieldCount());
}

static void GraphicsPage()
{
    Section("Display");
    Setting("Renderer");
    if (BeginDropdown("##backend", RenderBackendName(RenderActiveBackend()))) {
        for (int i = 0; i < RENDER_BACKEND_COUNT; i++) {
            RenderBackend backend = (RenderBackend)i;
            if (!RenderBackendAvailable(backend)) continue;
            bool selected = backend == RenderActiveBackend();
            if (Option(RenderBackendName(backend), selected)) RenderRequestBackend(backend);
            if (selected) ImGui::SetItemDefaultFocus();
        }
        ImGui::EndCombo();
    }
    if (RenderBackendError()[0]) Note(alarm, "%s", RenderBackendError());
    bool fullscreen = (SDL_GetWindowFlags(window) & SDL_WINDOW_FULLSCREEN) != 0;
    if (Switch("Full screen", fullscreen, "Alt+Enter or F11")) SDL_SetWindowFullscreen(window, !fullscreen);
    Toggle("Widescreen", portSettings.widescreen);
    const char *const rates[] = {"Uncapped", "Display refresh (VSync)", "Capped",
                                 portPal ? "PS1 (25 FPS)" : "PS1 (30 FPS)"};
    Setting("Frame rate", "VSync matches your display refresh rate for smoother motion.");
    if (Dropdown("##rate", &portSettings.frameRate, rates, IM_ARRAYSIZE(rates))) Changed();
    if (portSettings.frameRate == FRAME_RATE_CAPPED) {
        Setting("Frame limit");
        if (ImGui::DragInt("##limit", &portSettings.frameCap, 1.f, 15, 1000, "%d FPS", ImGuiSliderFlags_AlwaysClamp)) Changed();
    }
    VideoStandard();
    Section("Image quality");
    Resolution();
    Toggle("Smooth track detail", portSettings.consoleTrackDetail, true, "Turn off to sharpen track textures one row at a time as on PS1.");
    Toggle("Depth buffer", portSettings.consoleDepth, true, "Turn off to use the PS1 draw order, which can put distant polygons in front.");
    Section("Visibility");
    const char *distances[] = {"PS1 distance", "Full track"};
    Setting("Draw distance");
    if (Dropdown("##distance", &portSettings.farView, distances, 2)) Changed();
    ImGui::BeginDisabled(!portSettings.farView);
    Toggle("Fade distant scenery", portSettings.fade, false, "Blend distant scenery into the sky at full draw distance.");
    Toggle("Distant engine flares", portSettings.farFlares, false, "Draw flares on ships beyond the original PS1 distance.");
    ImGui::EndDisabled();
    Section("Texture pack");
    HdTextures();
    Browser();
}

static void GamePage()
{
    Section("Start-up");
    Toggle("Skip logos", portSettings.skipLogos);
    Toggle("Skip intro movie", portSettings.skipIntro);
#ifndef __EMSCRIPTEN__
    Toggle("Check for updates", portSettings.noUpdateCheck, true, "Check GitHub for new releases once at launch.");
#endif
    Section("Single player");
    Toggle("Pause on focus loss", portSettings.noFocusPause, true);
}

static void ControlsPage()
{
    Section("Controller");
    const char *padTypes[] = {"Automatic", "Digital pad", "neGcon"};
    int padType = SDL_clamp(portSettings.negconPad, 0, 2);
    Setting("Pad type", "Automatic detects a neGcon on a raphnet PSX-to-USB adapter. Configure twist and analogue buttons in game.");
    if (Dropdown("##pad", &padType, padTypes, IM_ARRAYSIZE(padTypes))) {
        portSettings.negconPad = padType;
        PsxPadSetType(0, padType == 0 ? PAD_AUTO : padType == 2 ? PAD_NEGCON : PAD_DIGITAL);
        Changed();
    }
    const char *steering[] = {"Analog", "Digital"};
    Setting("Stick steering", "Analog follows stick travel. The D-pad and keyboard always use digital steering.");
    if (Dropdown("##steering", &portSettings.digitalSteering, steering, 2)) Changed();
    Toggle("Vibration", portSettings.noRumble, true, "Feel impacts and judge launch thrust through the controller.");
    ImGui::BeginDisabled(portSettings.noRumble);
    int strength = portSettings.rumbleStrength > 0 ? portSettings.rumbleStrength : 100;
    Setting("Strength");
    if (ImGui::SliderInt("##rumble", &strength, 50, 300, "%d%%")) portSettings.rumbleStrength = strength;
    if (ImGui::IsItemDeactivatedAfterEdit()) Changed();
    ImGui::EndDisabled();
    Section("Touch controls");
    TouchControls();
}

static void AudioPage()
{
    Section("Sound effects");
    const char *surround[] = {"Off", "Pro Logic receiver", "Headphones"};
    Setting("Dolby Surround");
    if (Dropdown("##surround", &portSettings.surround, surround, 3)) Changed();
    Note(steelText, "Choose Stereo in the game to use rear-channel effects with a receiver or headphones.");
    Section("Soundtrack");
    Music();
    Browser();
}

static void SavesPage()
{
    SavesTab();
    Browser();
}

static void UseSaves(const char *path)
{
    SDL_strlcpy(portSettings.saveDir, path, sizeof(portSettings.saveDir));
    Changed();
}

static void UseDiscs(const char *path)
{
    discDirMessage[0] = 0;
    if (!path[0] || PortFolderWritable(path)) {
        SDL_strlcpy(portSettings.discDir, path, sizeof(portSettings.discDir));
        Changed();
    } else {
        SDL_snprintf(discDirMessage, sizeof(discDirMessage), "%s cannot be written.", path);
    }
}

// A folder's picker answered: its path into the row, as if typed.
static void TakeFolder(Picker *picker, char (&edit)[1024], void (*apply)(const char *))
{
    if (char *chosen = PickerTake(picker)) {
        SDL_strlcpy(edit, chosen, sizeof(edit));
        SDL_free(chosen);
        apply(edit);
    }
}

static void FilesPage()
{
#ifndef __EMSCRIPTEN__
    XlDisc();
#endif
    Section("More tracks");
    Toggle("Enable Concept tracks", portSettings.conceptTracks, false,
           "Five new circuits, and the .trk files in the custom tracks folder. The track viewer lists them either way.");
    Note(steelText, portSettings.conceptTracks ? "In Racing Class, on the CONCEPT line." : "Adds a CONCEPT line to Racing Class.");
    OriginalWipeout();
    Wipeout64();

    Section("Folders");
    PathSetting({"Settings", PortSettingsPath(), nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, PortDataFolder()});
    if (PortPortable()) Note(steelText, "Portable: portable.txt is beside the program, so its files stay in its folder.");
    if (PortDataFolderNote()[0]) Note(gold, "%s", PortDataFolderNote());
    if (PortSettingsProblem()[0]) Note(alarm, "%s", PortSettingsProblem());

    TakeFolder(&savesPicker, saveDirEdit, UseSaves);
    PathSetting({"Saves", nullptr, saveDirEdit, UseSaves, nullptr, &savesPicker, nullptr, "Folder...", PortDataFolder(), "Default", portConfig.savePath});
    const char *configured = portSettings.saveDir[0] ? portSettings.saveDir : PortDataFolder();
    if (PortSavesFolderNote()[0]) {
        Note(gold, "%s", PortSavesFolderNote());
    } else if (portConfig.savePath && strncmp(configured, portConfig.savePath, strlen(configured)) != 0) {
        Note(gold, "Used from the next time you start the game.");
    }
#ifndef __EMSCRIPTEN__
    TakeFolder(&discsPicker, discDirEdit, UseDiscs);
    PathSetting({"Unpacked discs", "Archives and CHDs are unpacked here, up to 700 MB a disc.", discDirEdit, UseDiscs, discDirMessage,
                 &discsPicker, nullptr, "Folder...", PortDataFolder(), "Default", portSettings.discDir[0] ? portSettings.discDir : PortDataFolder()});
    if (discDirMessage[0]) Note(alarm, "%s", discDirMessage);
#endif
    if (*PortTracksFolder()) {
        PathSetting({"Custom tracks", "Put .trk files here; the game reads them once, as it first lists them. Only install ones you trust.", nullptr, nullptr, nullptr, nullptr,
                     nullptr, nullptr, nullptr, nullptr, PortTracksFolder()});
    }
    Browser();
}

struct ConsolePage {
    const char *id, *title, *group;
    void (*draw)();
};

static const ConsolePage pages[] = {
    {"stats", "Performance", "Tools", PerformancePage},
    {"viewer", "Track Viewer", nullptr, TrackViewerTab},
    {"recorder", "Recorder", nullptr, RecorderTab},
    {"graphics", "Graphics", "Settings", GraphicsPage},
    {"game", "Game", nullptr, GamePage},
    {"controls", "Controls", nullptr, ControlsPage},
    {"audio", "Audio", nullptr, AudioPage},
    {"saves", "Saves", "Data", SavesPage},
    {"files", "Files", nullptr, FilesPage},
};

static int ConsolePageIndex(const char *id)
{
    for (int i = 0; id && i < IM_ARRAYSIZE(pages); i++)
        if (!SDL_strcasecmp(id, pages[i].id)) return i;
    return 0;
}

static void ConsoleStyle(float em)
{
    ImGuiStyle &s = ImGui::GetStyle();
    s.WindowBorderSize = s.ChildBorderSize = 0;
    s.ScrollbarSize = .75f * em;
    s.GrabMinSize = .65f * em;
    s.FramePadding = ImVec2(.72f*em, .4f*em);
    s.ItemSpacing = ImVec2(.6f*em, .42f*em);
    s.WindowPadding = ImVec2(1.2f*em, 0);
    s.CellPadding = ImVec2(.25f*em,.3f*em);
    s.Colors[ImGuiCol_NavCursor].w = 0; // (FocusEdge)
}

// The keyboard's or gamepad's place: a gold edge on the control itself, over all it draws (Dear ImGui's own stands off
// it, across its neighbours and under what is drawn next). The sidebar's rows and the lists light up instead.
static void FocusEdge(float em)
{
    const ImGuiContext &g = *ImGui::GetCurrentContext();
    ImGuiWindow *at = g.NavWindow;
    if (!g.NavCursorVisible || !g.NavIdIsAlive || !at || at->Flags & ImGuiWindowFlags_Popup || g.IO.WantTextInput) return;
    const ImRect edge = ImGui::WindowRectRelToAbs(at, at->NavRectRel[g.NavLayer]);
    at->DrawList->PushClipRect(at->InnerRect.Min, at->InnerRect.Max);
    at->DrawList->AddRect(edge.Min, edge.Max, ImGui::GetColorU32(gold), 0, 0, SDL_max(2.f, SDL_roundf(.1f * em)));
    at->DrawList->PopClipRect();
}

static void Console(void)
{
    static int page = ConsolePageIndex(SDL_getenv("WIPEOUT_DEBUG_UI"));
    if (showRecorder) {
        page = ConsolePageIndex("recorder");
        showRecorder = false;
    }
    const ImGuiViewport *view = ImGui::GetMainViewport();
    const ImGuiStyle saved = ImGui::GetStyle();
    ImGui::PushFont(consoleFont, 16);
    const float em = ImGui::GetFontSize(), w = view->WorkSize.x, h = view->WorkSize.y, line = Keyline();
    const bool compact = w < 40*em || h < 21*em;
    const float header = SDL_ceilf(3.2f*em), sidebar = compact ? 0 : SDL_ceilf(13*em);
    ConsoleStyle(em);
    ImGui::SetNextWindowPos(view->WorkPos);
    ImGui::SetNextWindowSize(view->WorkSize);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0,0));
    ImGui::Begin("Debug console", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                 ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoScrollWithMouse);
    ImGui::PopStyleVar();
    ImDrawList *draw = ImGui::GetWindowDrawList();
    ImVec2 p = ImGui::GetWindowPos();
    draw->AddRectFilled(p, ImVec2(p.x+w,p.y+header), petrol);
    draw->AddRectFilled(ImVec2(p.x,p.y+header-line), ImVec2(p.x+w,p.y+header), keyline);
    const float top = SDL_floorf((header - ImGui::GetFrameHeight())*.5f);
    if (compact) {
        ImGui::SetCursorPos(ImVec2(em,top));
        ImGui::SetNextItemWidth(SDL_min(w-5*em, 13*em));
        if (BeginDropdown("##page", pages[page].title)) {
            for (int i = 0; i < IM_ARRAYSIZE(pages); ++i)
                if (Option(pages[i].title, i == page)) page = i;
            ImGui::EndCombo();
        }
    } else {
        const float middle = p.y + (header-line)*.5f;
        Letters(draw, p.x+em, middle, 1.1f*em, sidebar-2*em, gold, "Wipeout XL");
        draw->AddRectFilled(ImVec2(p.x+sidebar-line,p.y), ImVec2(p.x+sidebar,p.y+header), keyline);
        Letters(draw, p.x+sidebar+1.2f*em, middle, 1.55f*em, w-sidebar-16*em, ImVec4(1,1,1,1), pages[page].title, "Performance");
    }
    bool preview = false, rowFocused = false;
    if (w >= 33*em) {
        ImGui::SetCursorPos(ImVec2(SDL_floorf(w-13.5f*em),top));
        ImGui::Button("Hold to preview", ImVec2(8.4f*em,0));
        preview = ImGui::IsItemActive();
    }
    ImGui::SetCursorPos(ImVec2(SDL_floorf(w-4.5f*em),top));
    if (ImGui::Button("Close", ImVec2(3.7f*em,0))) consoleOpen = false;
    Hint("Esc or ~");
    if (!preview) {
        draw->AddRectFilled(ImVec2(p.x,p.y+header), ImVec2(p.x+w,p.y+h), field);
        if (!compact) {
            draw->AddRectFilled(ImVec2(p.x+sidebar-line,p.y+header), ImVec2(p.x+sidebar,p.y+h), keyline);
            ImGui::SetCursorPos(ImVec2(0,header));
            ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(em,0));
            ImGui::BeginChild("Navigation", ImVec2(sidebar-line, h-header), ImGuiChildFlags_AlwaysUseWindowPadding);
            ImGui::PopStyleVar();
            ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0,0));
            for (int i = 0; i < IM_ARRAYSIZE(pages); ++i) {
                if (pages[i].group) Section(pages[i].group);
                ImGui::PushID(i);
                const ImVec2 a(ImGui::GetWindowPos().x, ImGui::GetCursorScreenPos().y), b(a.x+sidebar-line, a.y+1.9f*em);
                if (ImGui::InvisibleButton("##page", ImVec2(sidebar-line-2*em, b.y-a.y), ImGuiButtonFlags_EnableNav)) page = i;
                ImDrawList *nav = ImGui::GetWindowDrawList();
                nav->PushClipRect(ImGui::GetWindowPos(), ImVec2(b.x, p.y+h));
                const bool focused = ImGui::IsItemFocused() && ImGui::GetCurrentContext()->NavCursorVisible;
                rowFocused |= focused;
                if (page == i || focused || ImGui::IsItemHovered()) nav->AddRectFilled(a, b, page == i ? burgundy : raised);
                Letters(nav, a.x+em, (a.y+b.y)*.5f, .8f*em, sidebar-2*em, focused ? gold : ImVec4(1,1,1,1), pages[i].title, "Performance");
                nav->PopClipRect();
                ImGui::PopID();
            }
            ImGui::PopStyleVar();
            if (ImGui::GetContentRegionAvail().y > 4 * em) {
                ImGui::SetCursorPosY(h-header-3.65f*em);
                ImGui::PushFont(consoleFont, 13);
                ImGui::TextDisabled("%s", RenderBackendName(RenderActiveBackend()));
                if (PORT_VERSION[0]) ImGui::TextDisabled("%s", PORT_VERSION);
                ImGui::PopFont();
            }
            ImGui::EndChild();
        }
        ImGui::SetCursorPos(ImVec2(sidebar,header));
        ImGui::PushStyleColor(ImGuiCol_ChildBg, ImGui::GetStyle().Colors[ImGuiCol_WindowBg]);
        ImGui::BeginChild(pages[page].id, ImVec2(0,0), ImGuiChildFlags_AlwaysUseWindowPadding);
        ImGui::PopStyleColor();
        pages[page].draw();
        ImGui::Dummy(ImVec2(0, PageFoot()));
        ImGui::EndChild();
    }
    if (!rowFocused) FocusEdge(em);
    ImGui::End();
    ImGui::PopFont();
    ImGui::GetStyle() = saved;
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
        f.pick = FLIGHT_SELECT;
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
}

static void FlightDetails(PortFlight &f, float em, ImVec4 accent, ImVec4 muted)
{
    const FlightSelection &s = f.selected;
    ImGui::Separator();
    ImGui::AlignTextToFramePadding();
    ImGui::TextColored(muted, "%s", !s.hit.depth ? "Selection" : s.hit.sky ? "Skybox" : s.hit.model ? "Scenery" : "Track");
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

// A way through a fork, as the navigator names it.
static bool ForkLeft(const FlightFork &fork, int way) { return (way != 0) == (fork.left != 0); }

static const char *ForkWay(const FlightFork &fork, int way)
{
    if (fork.pit) return way ? "Pit lane" : "Main";
    return ForkLeft(fork, way) ? "Left" : "Right";
}

static void ForkName(const FlightRun &run, int index, char *out, size_t size)
{
    int number = 0, all = 0;
    for (int i = 0; i < run.forkCount; ++i) {
        if (run.forks[i].pit) continue;
        ++all;
        if (i <= index) ++number;
    }
    if (run.forks[index].pit) SDL_strlcpy(out, "Pit lane", size);
    else if (all > 1) SDL_snprintf(out, size, "Fork %d", number);
    else SDL_strlcpy(out, "Fork", size);
}

// What the navigator marks on the lap: its start line, then its checkpoints in the order they are passed.
struct FlightMark { int segment, number, seconds; double along; };

static int FlightMarks(const PortFlight &f, FlightMark *marks)
{
    auto find = [&](int section) {
        for (int i = 0; i < f.count; ++i) if (f.map[i].section == section) return i;
        return -1;
    };
    // How far round the lap a segment is, and whether it is only a few sections past the start.
    auto along = [&](int segment, bool &atStart) {
        for (int i = 0; i < f.run.count; ++i) {
            if (f.run.points[i].segment != segment) continue;
            atStart = i < 4;
            return f.run.points[i].at;
        }
        atStart = false;
        return f.run.length + f.map[segment].section;
    };
    int count = 0;
    const int start = find(f.startLine);
    if (start >= 0) marks[count++] = {start, 0, 0, 0};
    const int first = count;
    for (int i = 0; i < f.gates; ++i) {
        const int segment = find(f.gateSection[i]);
        if (segment < 0) continue;
        bool atStart;
        const double at = along(segment, atStart);
        // (the first gate is the start line's own, or just past it)
        if (first && (segment == start || atStart)) { marks[0].seconds = f.gateSeconds[i]; continue; }
        int k = count++;
        for (; k > first && marks[k-1].along > at; --k) marks[k] = marks[k-1];
        marks[k] = {segment, 0, f.gateSeconds[i], at};
    }
    for (int k = first; k < count; ++k) marks[k].number = k-first+1;
    return count;
}

static void FlightNavigator(PortFlight &f, float em, ImVec4 accent, ImVec4 muted)
{
    const ImVec2 title = ImGui::GetCursorScreenPos();
    ImGui::Dummy({0, em}); // (written below, once it is known what the pointer is over)
    FlightRun &run = f.run;
    const int forks = run.count ? run.forkCount : 0;
    // Reserve the same space for the camera and selection before and after a pick.
    const float width = ImGui::GetContentRegionAvail().x;
    // (the forks' choices go two to a row and take most of their room from below the map)
    const int across = SDL_min(forks, 2);
    const float row = em*1.5f + ImGui::GetStyle().ItemSpacing.y, rows = forks ? (forks+across-1)/across*row : 0;
    const float size = SDL_min(width, SDL_max(7*em, SDL_min(ImGui::GetContentRegionAvail().y - 16*em,
                                                            ImGui::GetContentRegionAvail().y - 13*em - rows)));
    const ImVec2 start = ImGui::GetCursorScreenPos();
    const ImVec2 origin(start.x+(width-size)*.5f, start.y);
    ImGui::InvisibleButton("##map", {width, size});
    ImDrawList *draw = ImGui::GetWindowDrawList();
    draw->AddRectFilled(start, {start.x+width,start.y+size}, raised);
    const float scale = (size - 2*em) / f.span;
    auto project = [&](float x, float z) {
        return ImVec2(origin.x + size*.5f + (x-f.midX)*scale, origin.y + size*.5f - (z-f.midZ)*scale);
    };
    const ImVec2 mouse = ImGui::GetMousePos();
    auto away = [&](ImVec2 a, ImVec2 b) {
        const float x = b.x-a.x, y = b.y-a.y, n = x*x+y*y;
        const float u = n > 0 ? SDL_clamp(((mouse.x-a.x)*x + (mouse.y-a.y)*y)/n, 0.f, 1.f) : 0;
        const float dx = mouse.x-a.x-u*x, dy = mouse.y-a.y-u*y;
        return dx*dx + dy*dy;
    };
    auto taken = [&](const FlightSegment &s) { return !forks || !s.fork || run.forks[s.fork-1].chosen == s.way; };
    // The segment nearest the pointer, on either way through the forks or only on the chosen route.
    auto nearest = [&](bool any, float &best) {
        int found = -1;
        best = width*width + size*size;
        for (int i = 0; i < f.count; ++i) {
            const FlightSegment &s = f.map[i];
            if (!any && !taken(s)) continue;
            const float d = away(project(s.x, s.z), project(s.endX, s.endZ));
            if (d < best) { best = d; found = i; }
        }
        return found;
    };

    // Pressing either way through a fork chooses it for the run. A drag then keeps to the chosen route.
    static bool choosing;
    static int lit; // the fork whose control the pointer was over
    const float reach = em*.8f;
    float best;
    const bool active = ImGui::IsItemActive(), over = active || ImGui::IsItemHovered();
    int under = over ? nearest(true, best) : -1;
    if (under >= 0 && (!forks || !f.map[under].fork || best > reach*reach)) under = -1;

    FlightMark marks[7];
    const int markCount = FlightMarks(f, marks);
    int marked = -1;
    float near = em*.7f*em*.7f;
    for (int k = 0; over && k < markCount; ++k) {
        const ImVec2 at = project(f.map[marks[k].segment].x, f.map[marks[k].segment].z);
        const float d = away(at, at);
        if (d < near) { near = d; marked = k; }
    }
    if (marked >= 0) {
        const int segment = marks[marked].segment;
        under = forks && f.map[segment].fork ? segment : -1;
    }
    if (ImGui::IsItemActivated()) {
        choosing = false;
        if (under >= 0) {
            const FlightSegment &s = f.map[under];
            FlightFork &fork = run.forks[s.fork-1];
            // (in a run the camera keeps its place)
            choosing = run.active && fork.chosen != s.way;
            fork.chosen = s.way;
        }
    }
    if (active && !choosing) {
        const int to = marked >= 0 ? marks[marked].segment : nearest(false, best);
        if (to >= 0) f.seek = f.map[to].section;
    }

    const ImU32 road = keyline, dim = IM_COL32(84,112,160,255), hot = IM_COL32(110,200,255,255);
    auto line = [&](const FlightSegment &s, ImU32 colour, float thick) {
        draw->AddLine(project(s.x, s.z), project(s.endX, s.endZ), colour, thick);
    };
    auto entry = [&](const FlightFork &fork, int way, ImU32 colour, float thick) {
        const FlightSegment &a = f.map[fork.from], &b = f.map[fork.first[way]];
        draw->AddLine(project(a.x, a.z), project(b.x, b.z), colour, thick);
    };
    for (int k = 0; k < forks; ++k) entry(run.forks[k], !run.forks[k].chosen, dim, em*.16f);
    for (int i = 0; i < f.count; ++i)
        if (!taken(f.map[i])) line(f.map[i], dim, em*.16f);
    if (run.active) {
        for (int i=0; i<run.count; ++i) {
            const FlightPoint &a = run.points[i], &b = run.points[(i+1)%run.count];
            draw->AddLine(project(a.xyz[0],a.xyz[2]), project(b.xyz[0],b.xyz[2]), a.at < run.distance ? ImGui::GetColorU32(accent) : road, em*.20f);
        }
    } else {
        for (int i = 0; i < f.count; ++i) {
            const FlightSegment &s = f.map[i];
            bool leaves = false;
            for (int k = 0; k < forks; ++k) leaves |= run.forks[k].from == i;
            if (taken(s) && !leaves) line(s, road, em*.20f);
        }
        for (int k = 0; k < forks; ++k) entry(run.forks[k], run.forks[k].chosen, road, em*.20f);
    }
    const int shown = under >= 0 && !active ? f.map[under].fork : lit;
    if (shown > 0 && shown <= forks) {
        const FlightFork &fork = run.forks[shown-1];
        for (int way = 0; way < 2; ++way) {
            const bool one = under >= 0 && !active;
            if (one && f.map[under].way != way) continue;
            const ImU32 colour = one || way == fork.chosen ? hot : steel;
            entry(fork, way, colour, em*.3f);
            for (int i = 0; i < f.count; ++i)
                if (f.map[i].fork == shown && f.map[i].way == way) line(f.map[i], colour, em*.3f);
        }
    }
    // A checkered bar across the road at the start line and a green one at each checkpoint, wide enough to
    // show beside the camera's arrow.
    const ImU32 ink = IM_COL32(10,14,15,255), green = IM_COL32(70,230,120,255);
    for (int k = markCount-1; k >= 0; --k) {
        const FlightSegment &s = f.map[marks[k].segment];
        const ImVec2 at = project(s.x, s.z), to = project(s.endX, s.endZ);
        const float n = SDL_max(.001f, SDL_sqrtf((to.x-at.x)*(to.x-at.x) + (to.y-at.y)*(to.y-at.y)));
        const float grow = k == marked && !active ? 1.25f : 1;
        const ImVec2 on((to.x-at.x)/n*grow, (to.y-at.y)/n*grow);
        auto corner = [&](float a, float c) { return ImVec2(at.x + on.x*a - on.y*c, at.y + on.y*a + on.x*c); };
        auto bar = [&](float a0, float a1, float c0, float c1, ImU32 colour) {
            draw->AddQuadFilled(corner(a0,c0), corner(a1,c0), corner(a1,c1), corner(a0,c1), colour);
        };
        const float edge = SDL_max(1.f, em*.1f);
        if (marks[k].number) {
            const float a = em*.15f, c = em*.7f;
            bar(-a-edge, a+edge, -c-edge, c+edge, ink);
            bar(-a, a, -c, c, taken(s) ? green : IM_COL32(50,130,100,255));
        } else {
            const float q = em*.25f;
            bar(-q-edge, q+edge, -3*q-edge, 3*q+edge, ink);
            for (int i = 0; i < 6; ++i) {
                const float a = i & 1 ? 0 : -q;
                bar(a, a+q, (i-3)*q, (i-2)*q, keyline);
            }
        }
    }
    ImVec2 p = project(f.x, f.z);
    p.x = SDL_clamp(p.x, origin.x+em, origin.x+size-em);
    p.y = SDL_clamp(p.y, origin.y+em, origin.y+size-em);
    const float x = SDL_sinf(f.yaw)*em, y = -SDL_cosf(f.yaw)*em;
    const ImVec2 a(p.x+x,p.y+y), b(p.x-.6f*(x+y),p.y+.6f*(x-y)), c(p.x-.6f*(x-y),p.y-.6f*(x+y));
    draw->AddTriangle(a, b, c, IM_COL32(10,14,15,255), em*.3f);
    draw->AddTriangleFilled(a, b, c, ImGui::GetColorU32(accent));
    // What is under the pointer is named over the map, where a tooltip would hide it.
    char name[24], hint[40] = "Navigator";
    const bool pointing = under >= 0 && !active;
    char section[32];
    SDL_snprintf(section,sizeof(section),"Section %03d",f.section);
    ImU32 tone = pointing ? hot : ImGui::GetColorU32(muted), sectionTone = ImGui::GetColorU32(ImGuiCol_Text);
    if (marked >= 0 && !active) {
        const FlightMark &m = marks[marked];
        if (m.number) SDL_snprintf(hint, sizeof(hint), "Checkpoint %d", m.number);
        else SDL_strlcpy(hint, "Start line", sizeof(hint));
        tone = m.number ? green : keyline;
        if (m.seconds) {
            SDL_snprintf(section, sizeof(section), "+%d s", m.seconds);
            sectionTone = green;
        }
    } else if (pointing) {
        const FlightSegment &s = f.map[under];
        const FlightFork &fork = run.forks[s.fork-1];
        const char *what = fork.pit ? (s.way ? "pit lane" : "main track") : ForkLeft(fork, s.way) ? "left fork" : "right fork";
        if (fork.chosen != s.way) SDL_snprintf(hint, sizeof(hint), "Take %s", what);
        else { SDL_strlcpy(hint, what, sizeof(hint)); hint[0] = SDL_toupper(hint[0]); }
    } else if (!forks) {
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Drag to jump to a section");
    } else if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal | ImGuiHoveredFlags_Stationary)) {
        ImGui::SetTooltip("Drag to jump to a section\nClick a fork to choose the run's way");
    }
    draw->AddText(title, tone, hint);
    draw->AddText({SDL_floorf(title.x + width - ImGui::CalcTextSize(section).x), title.y}, sectionTone, section);

    // The same choice for each fork, for where its two ways lie too close to tell apart on the map.
    lit = 0;
    for (int k = 0; k < forks; ++k) {
        FlightFork &fork = run.forks[k];
        ForkName(run, k, name, sizeof(name));
        const float gap = em*.4f, cell = SDL_floorf((width - gap*(across-1))/across), h = em*1.5f;
        if (k % across) ImGui::SameLine(0, gap);
        ImGui::PushID(k);
        ImGui::BeginGroup();
        const float tag = fork.pit ? 0 : SDL_ceilf(ImGui::CalcTextSize(name).x + em*.5f), half = SDL_floorf((cell-tag)*.5f);
        ImVec2 at = ImGui::GetCursorScreenPos();
        if (tag) {
            ImGui::Dummy({tag, h});
            draw->AddText({at.x, SDL_floorf(at.y+(h-em)*.5f)}, ImGui::GetColorU32(muted), name);
            ImGui::SameLine(0, 0);
        }
        for (int side = 0; side < 2; ++side) {
            const int way = fork.pit || !fork.left ? side : !side;
            const bool on = fork.chosen == way;
            const char *word = ForkWay(fork, way);
            if (side) ImGui::SameLine(0, 0);
            at = ImGui::GetCursorScreenPos();
            const ImVec2 end(at.x+half, at.y+h), text = ImGui::CalcTextSize(word);
            if (ImGui::InvisibleButton(word, {half, h})) fork.chosen = way;
            const bool hover = ImGui::IsItemHovered();
            draw->AddRectFilled(at, end, on ? petrol : hover ? burgundy : raised);
            draw->AddRect(at, end, ImGui::GetColorU32(ImGuiCol_Border));
            draw->AddText({SDL_floorf(at.x+(half-text.x)*.5f), SDL_floorf(at.y+(h-em)*.5f)}, on ? ImGui::GetColorU32(accent) : hover ? keyline : steel, word);
        }
        ImGui::EndGroup();
        if (ImGui::IsItemHovered()) {
            lit = k+1;
            ImGui::SetTooltip("%s: choose the way the run takes", name);
        }
        ImGui::PopID();
    }
}

static void FlightInspector(PortFlight &f, float em, ImVec4 accent, ImVec4 muted)
{
    if (f.map) FlightNavigator(f, em, accent, muted);
    ImGui::Spacing();
    ImGui::TextColored(muted, "Camera");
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
    ImU32 ink = keyline;
    if (hover || !direction)
        d->AddRectFilled(a,b,direction ? burgundy : hover ? burgundyLit : burgundy);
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
    if (BeginDropdown("##rate",label)) {
        for (double rate : {.1,.25,.5,1.,2.}) {
            SDL_snprintf(label,sizeof(label),"%.2gx",rate);
            if (Option(label,s.speed == rate)) s.speed = rate;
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
    const ImU32 playhead = keyline, key = ImGui::GetColorU32(gold);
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
    const ImU32 muted = steel;
    for (int i=0; i<3; ++i) {
        float y = top+2.5f*em+i*row;
        d->AddRectFilled({left,y},{right,y+row-1},raised);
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
                    d->AddRectFilled({a,y+2},{b-1,y+row-3},here ? burgundyLit : petrol);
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
            d->AddLine({px,y},{px,bottom},IM_COL32(244,180,40,54));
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
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {style.WindowPadding.x, SDL_roundf(style.WindowPadding.y)});
        const bool clips = ImGui::BeginPopup("##clips");
        ImGui::PopStyleVar();
        if (clips) {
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
                d->AddLine(project(i-1),project(i),IM_COL32(248,248,248,150),em*.12f);
        }
        for (int i=0; i<s.count; ++i) {
            int at = SDL_clamp((int)SDL_round(s.keys[i]*(FLIGHT_SAMPLES-1.)/s.length),0,FLIGHT_SAMPLES-1);
            if (s.route[at][2] > 16)
                d->AddCircleFilled(project(at),em*.25f,ImGui::GetColorU32(gold));
        }
        if (s.route[FLIGHT_SAMPLES][2] > 16)
            d->AddCircle(project(FLIGHT_SAMPLES),em*.5f,IM_COL32(240,246,255,240),0,em*.1f);
    }
    float x=v->Pos.x+em*1.35f;
    const ImU32 grey = steel;
    d->AddText({x,top+em},IM_COL32_WHITE,*s.motion ? s.motion : "Static mesh");
    if (*s.trigger) d->AddText({x,top+em*2.45f},grey,s.trigger);
    if (!s.pose.visible) d->AddText({x,top+em*4},ImGui::GetColorU32(gold),"Hidden at this frame");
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
    // Reserve the widest RGB readout before drawing it, even on a single bright pixel.
    ImGui::SetNextWindowSize({lensWidth, 0});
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
    ImGui::PushFont(consoleFont, SDL_min(16.f, v->Size.x/(47*ImGui::GetIO().FontGlobalScale)));
    const ImVec4 accent = gold, muted = steelText;
    const float em = ImGui::GetFontSize(), bar = SDL_ceilf(em * 2.9f), width = v->Size.x;
    const ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
        ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoScrollWithMouse;
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(.85f*em, .58f*em));
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(.6f*em, .32f*em));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize,0);
    ImGui::PushStyleColor(ImGuiCol_CheckMark,accent);
    ImGui::PushStyleColor(ImGuiCol_TextDisabled,muted);
    if (f.hidden || f.studio.model) {
        if (!f.hidden) FlightStudioView(f,v,em,bar,flags,muted);
        FlightPixels(f,v,em,accent);
        ImGui::PopStyleColor(2);
        ImGui::PopStyleVar(4);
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
    if (ImGui::Button("H")) { f.hidden = 1; f.run.scrubbing = 0; }
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("H  /  show or hide viewport tools");
    ImGui::SameLine();
    ImGui::PushStyleColor(ImGuiCol_Button, burgundy);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, burgundyLit);
    ImGui::PushStyleColor(ImGuiCol_Border, keyline);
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
        ImGui::TextColored(accent, "Lap %02d", r.lap);
        ImGui::SameLine();
        float progress = r.length ? (float)(100*r.distance/r.length) : 0;
        ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - em*8);
        if (ImGui::SliderFloat("##travel", &progress, 0, 100, "%.1f%%", ImGuiSliderFlags_NoInput))
            r.distance = r.length*progress/100.;
        r.scrubbing = ImGui::IsItemActive();
        ImGui::SameLine();
        ImGui::Text("Section %03d", f.section);
        ImGui::TextColored(muted, "Space  Pause / resume    Right drag  Look    F  Face forward    WASD  Fly freely    R  Stop run");
    } else {
        ImGui::TextColored(muted,"Section");
        ImGui::SameLine();
        int section = f.section;
        ImGui::SetNextItemWidth(width > em*48 ? width - em*32 : width - em*7);
        if (ImGui::SliderInt("##section", &section, 0, f.count-1, "%03d", ImGuiSliderFlags_NoInput)) f.seek = section;
        if (width > em*48) {
            ImGui::SameLine(); ImGui::TextColored(ImVec4(1,.48f,.43f,1),"X"); ImGui::SameLine(); ImGui::Text("%7.0f",f.x);
            ImGui::SameLine(); ImGui::TextColored(accent,"Y"); ImGui::SameLine(); ImGui::Text("%7.0f",-f.y);
            ImGui::SameLine(); ImGui::TextColored(ImVec4(.42f,.68f,1,1),"Z"); ImGui::SameLine(); ImGui::Text("%7.0f",f.z);
        }
        ImGui::TextColored(muted, "O  Isolate    Right drag  Look    Middle drag  Pan    WASD  Move    Q/E  Lift    Space  Freeze    P  Pixels    Enter  %s", destination);
    }
    ImGui::End();
    FlightPicking(f, v, em, accent);
    FlightPixels(f,v,em,accent);
    ImGui::PopStyleColor(2);
    ImGui::PopStyleVar(4);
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
        portFlight.overTools = ImGui::GetIO().WantCaptureMouse;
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
