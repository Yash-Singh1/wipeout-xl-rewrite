/* Target scales survive the settings file and environment override. */
#include <SDL3/SDL.h>
#include <assert.h>
#include <stdlib.h>
#include <unistd.h>
static char directory[128];
static char *TestPrefPath(const char *org, const char *app)
{
    (void)org;
    (void)app;
    return SDL_strdup(directory);
}
#define SDL_GetPrefPath TestPrefPath
#include "../../platform/folder.c"
#include "../../platform/settings.c"
#undef SDL_GetPrefPath
PortConfig portConfig;

int main(void)
{
    for (int render = 1; render <= 16; render++) for (int target = 0; target <= 16; target++) {
        int box = PortDownsampleTarget(render, target, DOWNSAMPLE_BOX);
        int adaptive = PortDownsampleTarget(render, target, DOWNSAMPLE_ADAPTIVE);
        assert(adaptive == SDL_min(render, target));
        assert(box <= adaptive && (!box || render % box == 0));
        for (int next = box + 1; next <= adaptive; next++) assert(render % next != 0);
    }
    assert(PortDownsampleTarget(4, 1, DOWNSAMPLE_BOX) == 1);
    assert(PortDownsampleTarget(8, 2, DOWNSAMPLE_BOX) == 2);
    assert(PortDownsampleTarget(16, 4, DOWNSAMPLE_BOX) == 4);
    assert(PortDownsampleTarget(8, 3, DOWNSAMPLE_BOX) == 2);
    char temp[] = "/tmp/wipeout-downsample-test-XXXXXX";
    assert(mkdtemp(temp));
    SDL_snprintf(directory, sizeof(directory), "%s/", temp);
    SDL_UnsetEnvironmentVariable(SDL_GetEnvironment(), "WIPEOUT_DOWNSAMPLE");
    SDL_UnsetEnvironmentVariable(SDL_GetEnvironment(), "WIPEOUT_DOWNSAMPLE_STYLE");
    assert(portSettings.downsample == 0 && portSettings.downsampleStyle == DOWNSAMPLE_BOX);
    PortSettingsLoad();
    assert(portSettings.graphicsBackend == -1);
    Set("graphics_backend", "0");
    assert(PortSettingsSave());
    PortSettingsLoad();
    assert(portSettings.graphicsBackend == RENDER_OPENGL);
    Set("graphics_backend", "-1");
    assert(PortSettingsSave());
    PortSettingsLoad();
    assert(portSettings.graphicsBackend == -1);
    /* a Mac's file from before VSync was its default keeps every setting but the old default's frame rate */
    {
        char file[256];
        FILE *old;
        SDL_snprintf(file, sizeof(file), "%swipeoutxl.ini", directory);
        assert((old = fopen(file, "w")));
        fputs("frame_rate = 0\nframe_cap = 90\n", old);
        fclose(old);
        PortSettingsLoad();
#ifdef SDL_PLATFORM_MACOS
        assert(portSettings.frameRate == FRAME_RATE_VSYNC && portSettings.frameCap == 90);
#else
        assert(portSettings.frameRate == FRAME_RATE_UNCAPPED && portSettings.frameCap == 90);
#endif
        portSettings.frameRate = FRAME_RATE_UNCAPPED; /* chosen since: kept */
        assert(PortSettingsSave());
        PortSettingsLoad();
        assert(portSettings.frameRate == FRAME_RATE_UNCAPPED);
    }
    /* smooth track detail is on until it is turned off, also with a file from before it */
    assert(!portSettings.consoleTrackDetail);
    portSettings.consoleTrackDetail = 1;
    assert(PortSettingsSave());
    portSettings.consoleTrackDetail = 0;
    PortSettingsLoad();
    assert(portSettings.consoleTrackDetail);
    portSettings.consoleTrackDetail = 0;
    Set("downsample", "1"); /* the old checkbox setting */
    assert(portSettings.downsample == 1);
    Set("downsample", "3");
    Set("downsample_style", "1");
    assert(PortSettingsSave());
    portSettings.downsample = portSettings.downsampleStyle = 0;
    PortSettingsLoad();
    assert(portSettings.downsample == 3 && portSettings.downsampleStyle == DOWNSAMPLE_ADAPTIVE);
    SDL_SetEnvironmentVariable(SDL_GetEnvironment(), "WIPEOUT_DOWNSAMPLE", "2", true);
    PortSettingsLoad();
    assert(portSettings.downsample == 2);
    SDL_SetEnvironmentVariable(SDL_GetEnvironment(), "WIPEOUT_DOWNSAMPLE", "0", true);
    PortSettingsLoad();
    assert(portSettings.downsample == 0);
    SDL_SetEnvironmentVariable(SDL_GetEnvironment(), "WIPEOUT_DOWNSAMPLE_STYLE", "0", true);
    PortSettingsLoad();
    assert(portSettings.downsampleStyle == DOWNSAMPLE_BOX);
    Set("downsample_style", "99"); assert(portSettings.downsampleStyle == DOWNSAMPLE_ADAPTIVE);
    Set("downsample_style", "-1"); assert(portSettings.downsampleStyle == DOWNSAMPLE_BOX);
    Set("downsample", "-4"); assert(portSettings.downsample == 0);
    Set("downsample", "999"); assert(portSettings.downsample == 16);
    unlink(path);
    rmdir(temp);
    puts("Downsampling target persists, legacy native target works, environment overrides and bounds hold: OK");
    return 0;
}
