/* The settings, saves and discs find a folder when the system's is not to be had, and the player is told; paths in
   a folder that can move are kept from there. Portable, everything is beside the program. */
#include <SDL3/SDL.h>
#include <assert.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
static char prefPath[256], homeFolder[256], basePath[256];
static char *TestPrefPath(const char *org, const char *app)
{
    (void)org;
    (void)app;
    SDL_SetError("no such drive");
    return prefPath[0] ? SDL_strdup(prefPath) : NULL;
}
static const char *TestUserFolder(SDL_Folder which)
{
    assert(which == SDL_FOLDER_HOME);
    return homeFolder;
}
static const char *TestBasePath(void)
{
    return basePath;
}
#define SDL_GetBasePath TestBasePath
#define SDL_GetPrefPath TestPrefPath
#define SDL_GetUserFolder TestUserFolder
#ifdef TEST_WINDOWS /* (the paths' text alone: this is not a Windows disk) */
#define _WIN32 1
#endif
#include "../../platform/folder.c"
#include "../../platform/settings.c"
PortConfig portConfig;

#ifdef TEST_WINDOWS
int main(void)
{
    char out[1024];

    SDL_strlcpy(folder, "D:\\PC Games\\Wipeout XL\\", sizeof(folder));
    PortPathStored("d:\\PC Games/Wipeout XL\\roms\\Disc 1.cue", out, sizeof(out));
    assert(!strcmp(out, "roms/Disc 1.cue"));
    PortPathStored("D:\\PC Games\\Wipeout XL", out, sizeof(out));
    assert(!strcmp(out, "."));
    PortPathStored("D:\\PC Games\\Wipeout XL 2\\disc.cue", out, sizeof(out));
    assert(!strcmp(out, "D:\\PC Games\\Wipeout XL 2\\disc.cue"));
    PortPathStored("C:\\disc.cue", out, sizeof(out));
    assert(!strcmp(out, "C:\\disc.cue"));
    SDL_strlcpy(folder, "E:\\Jeux \xC3\xA9t\xC3\xA9\\", sizeof(folder)); /* another drive, another name */
    PortPathUsed("roms/Disc 1.cue", out, sizeof(out));
    assert(!strcmp(out, "E:\\Jeux \xC3\xA9t\xC3\xA9\\roms\\Disc 1.cue"));
    PortPathUsed(".", out, sizeof(out));
    assert(!strcmp(out, "E:\\Jeux \xC3\xA9t\xC3\xA9\\"));
    PortPathUsed("C:\\disc.cue", out, sizeof(out));
    assert(!strcmp(out, "C:\\disc.cue"));
    PortPathUsed("\\\\server\\share\\disc.cue", out, sizeof(out));
    assert(!strcmp(out, "\\\\server\\share\\disc.cue"));
    puts("Windows paths keep to a folder whose drive letter changes: OK");
    return 0;
}
#else
static const char *root; /* an empty folder for the test */

/* As at a new start of the game. */
static void Restart(void)
{
    folder[0] = note[0] = savesNote[0] = 0;
    usual = lost = portable = refused = 0;
    memset(&portSettings, 0, sizeof(portSettings));
    path[0] = problem[0] = 0;
    PortSettingsLoad();
}

static void Put(const char *name, const char *text)
{
    char file[512];

    SDL_snprintf(file, sizeof(file), "%s/%s", root, name);
    assert(SDL_SaveFile(file, text, strlen(text)));
}

static int Has(const char *name, const char *text)
{
    char file[512], *data;
    int found;

    SDL_snprintf(file, sizeof(file), "%s/%s", root, name);
    data = SDL_LoadFile(file, NULL);
    found = data && strstr(data, text);
    SDL_free(data);
    return found;
}

static void Mode(const char *name, int mode)
{
    char file[512];

    SDL_snprintf(file, sizeof(file), "%s/%s", root, name);
    assert(!chmod(file, (mode_t)mode));
}

static void Portable(void)
{
    char wanted[512], from[512], to[512], out[1024];

    /* beside a Mac's .app: nothing changes without the file */
    SDL_snprintf(to, sizeof(to), "%s/stick/Wipeout XL.app/Contents/Resources", root);
    assert(SDL_CreateDirectory(to));
    SDL_snprintf(basePath, sizeof(basePath), "%s/", to);
    Restart();
    assert(!PortPortable() && !strcmp(PortDataFolder(), prefPath));
    Put("stick/portable.txt", "");
    Restart();
    SDL_snprintf(wanted, sizeof(wanted), "%s/stick/", root);
    assert(PortPortable() && !strcmp(PortDataFolder(), wanted) && !PortDataFolderNote()[0]);
    assert(!strcmp(PortSavesFolder(), wanted));
    SDL_snprintf(portSettings.discPath, sizeof(portSettings.discPath), "%s/stick/disc.zip", root);
    SDL_snprintf(portSettings.discDir, sizeof(portSettings.discDir), "%s/stick/big", root);
    assert(PortSettingsSave() && Has("stick/wipeoutxl.ini", "disc = disc.zip\n"));
    assert(Has("stick/wipeoutxl.ini", "disc_dir = big\n"));

    /* the folder moved, and beside an .AppImage there (which runs from where it is mounted) */
    SDL_snprintf(from, sizeof(from), "%s/stick", root);
    SDL_snprintf(to, sizeof(to), "%s/cl\xC3\xA9 usb", root);
    assert(SDL_RenamePath(from, to));
    SDL_strlcpy(basePath, "/tmp/.mount_Wipeout/usr/bin/", sizeof(basePath));
    SDL_snprintf(out, sizeof(out), "%s/Wipeout XL.AppImage", to);
    SDL_SetEnvironmentVariable(SDL_GetEnvironment(), "APPIMAGE", out, true);
    SDL_SetEnvironmentVariable(SDL_GetEnvironment(), "APPDIR", "/tmp/.mount_Wipeout", true);
    Restart();
    SDL_snprintf(wanted, sizeof(wanted), "%s/disc.zip", to);
    assert(PortPortable() && !strcmp(portSettings.discPath, wanted));
    SDL_snprintf(wanted, sizeof(wanted), "%s/big/discs/", to);
    PortDiscsFolder(out, sizeof(out));
    assert(!strcmp(out, wanted));

    /* the variables of another AppImage, a launcher that started the program, are not its own */
    SDL_snprintf(basePath, sizeof(basePath), "%s/pref/", root);
    Restart();
    assert(!PortPortable() && !strcmp(PortDataFolder(), prefPath));
    SDL_UnsetEnvironmentVariable(SDL_GetEnvironment(), "APPIMAGE");
    SDL_UnsetEnvironmentVariable(SDL_GetEnvironment(), "APPDIR");

    if (geteuid() != 0) {
        /* a folder that cannot be written: the usual one, and it is said */
        SDL_snprintf(basePath, sizeof(basePath), "%s/", to);
        Mode("cl\xC3\xA9 usb", 0500);
        Restart();
        Mode("cl\xC3\xA9 usb", 0700);
        assert(!PortPortable() && PortPortableRefused() && !strcmp(PortDataFolder(), prefPath));
        assert(strstr(PortDataFolderNote(), "portable.txt"));
    }
}

int main(int argc, char **argv)
{
    char wanted[512], out[1024];

    assert(argc == 2);
    root = argv[1];
    SDL_snprintf(homeFolder, sizeof(homeFolder), "%s/home/", root);

    /* the usual folder works: used as ever, its paths as they are, nothing left in it */
    SDL_snprintf(prefPath, sizeof(prefPath), "%s/pref/", root);
    Restart();
    assert(!strcmp(PortDataFolder(), prefPath) && !PortDataFolderNote()[0] && !PortDataFolderLost());
    assert(!strcmp(PortSavesFolder(), prefPath) && !PortSavesFolderNote()[0]);
    PortDiscsFolder(out, sizeof(out));
    SDL_snprintf(wanted, sizeof(wanted), "%s/pref/discs/", root);
    assert(!strcmp(out, wanted));
    /* A fresh install and a settings file from before Concept both start off. */
    assert(!portSettings.conceptTracks);
    Put("pref/wipeoutxl.ini", "skip_intro = 1\n");
    Restart();
    assert(portSettings.skipIntro && !portSettings.conceptTracks);
    portSettings.conceptTracks = 1;
    assert(PortSettingsSave());
    Restart();
    assert(portSettings.conceptTracks);
    portSettings.conceptTracks = 0;
    assert(PortSettingsSave());
    Restart();
    assert(!portSettings.conceptTracks);
    SDL_snprintf(portSettings.discPath, sizeof(portSettings.discPath), "%s/pref/disc.cue", root);
    SDL_strlcpy(portSettings.musicFolder, "songs", sizeof(portSettings.musicFolder));
    assert(PortSettingsSave() && !PortSettingsProblem()[0]);
    SDL_snprintf(wanted, sizeof(wanted), "disc = %s/pref/disc.cue\n", root);
    assert(Has("pref/wipeoutxl.ini", wanted));
    Restart();
    assert(!strcmp(portSettings.musicFolder, "songs"));
    SDL_snprintf(out, sizeof(out), "%s/pref/wipeoutxl.tmp", root);
    assert(!SDL_GetPathInfo(out, NULL));

    /* no usual folder: another, the player told, and what is set there is there at the next start */
    prefPath[0] = 0;
    Restart();
    SDL_snprintf(wanted, sizeof(wanted), "%s/home/WipeoutXL/", root);
    assert(!strcmp(PortDataFolder(), wanted) && !PortDataFolderLost());
    assert(strstr(PortDataFolderNote(), "no such drive") && strstr(PortDataFolderNote(), wanted));
    SDL_snprintf(portSettings.discPath, sizeof(portSettings.discPath), "%s/home/WipeoutXL/roms/disc.cue", root);
    SDL_strlcpy(portSettings.originalPath, "/elsewhere/disc.cue", sizeof(portSettings.originalPath));
    SDL_snprintf(portSettings.saveDir, sizeof(portSettings.saveDir), "%s/home/WipeoutXL", root);
    assert(PortSettingsSave());
    assert(Has("home/WipeoutXL/wipeoutxl.ini", "disc = roms/disc.cue\n"));
    assert(Has("home/WipeoutXL/wipeoutxl.ini", "original = /elsewhere/disc.cue\n"));
    assert(Has("home/WipeoutXL/wipeoutxl.ini", "save_dir = .\n"));
    Restart();
    SDL_snprintf(wanted, sizeof(wanted), "%s/home/WipeoutXL/roms/disc.cue", root);
    assert(!strcmp(portSettings.discPath, wanted) && !strcmp(portSettings.originalPath, "/elsewhere/disc.cue"));
    assert(!strcmp(PortSavesFolder(), PortDataFolder()));

    if (geteuid() != 0) { /* (root writes everywhere) */
        /* a usual folder that can only be read: its settings and saves go on in the other, copied once */
        SDL_snprintf(prefPath, sizeof(prefPath), "%s/pref/", root);
        SDL_snprintf(homeFolder, sizeof(homeFolder), "%s/home2/", root);
        Put("pref/wipeoutxl.ini", "far_view = 0\nshow_fps = 1\n");
        Put("pref/memcard0.mcr", "card");
        Mode("pref", 0500);
        Restart();
        assert(strstr(PortDataFolderNote(), prefPath) && portSettings.showFps == 1);
        assert(Has("home2/WipeoutXL/memcard0.mcr", "card"));
        portSettings.showFps = 0;
        assert(PortSettingsSave());
        Restart();
        assert(portSettings.showFps == 0);

        /* nowhere to write: said, not hidden */
        SDL_snprintf(homeFolder, sizeof(homeFolder), "%s/pref/", root);
        Restart();
        assert(PortDataFolderLost() && strstr(PortDataFolderNote(), "lost"));
        assert(!strcmp(PortDataFolder(), prefPath) && portSettings.showFps == 1);
        Mode("pref", 0700);

        /* a settings file that cannot be written */
        Mode("pref/wipeoutxl.ini", 0400);
        Restart();
        assert(!PortDataFolderNote()[0] && !PortSettingsSave() && strstr(PortSettingsProblem(), "wipeoutxl.ini"));
        Mode("pref/wipeoutxl.ini", 0600);
        assert(PortSettingsSave() && !PortSettingsProblem()[0]);
    }

    /* a chosen saves folder on a drive that is gone: the settings folder's, the choice kept */
    SDL_snprintf(prefPath, sizeof(prefPath), "%s/pref/", root);
    Restart();
    SDL_strlcpy(portSettings.saveDir, "/dev/null/saves", sizeof(portSettings.saveDir));
    assert(!strcmp(PortSavesFolder(), prefPath) && strstr(PortSavesFolderNote(), "/dev/null/saves"));
    assert(!strcmp(portSettings.saveDir, "/dev/null/saves"));

    /* the unpacked discs' own folder, or the settings' when that is gone */
    SDL_snprintf(portSettings.discDir, sizeof(portSettings.discDir), "%s/big", root);
    PortDiscsFolder(out, sizeof(out));
    SDL_snprintf(wanted, sizeof(wanted), "%s/big/discs/", root);
    assert(!strcmp(out, wanted));
    SDL_strlcpy(portSettings.discDir, "/dev/null/big", sizeof(portSettings.discDir));
    PortDiscsFolder(out, sizeof(out));
    SDL_snprintf(wanted, sizeof(wanted), "%s/pref/discs/", root);
    assert(!strcmp(out, wanted));

    Portable();
    puts("Settings, saves and discs keep a folder when the usual one fails, and say so: OK");
    return 0;
}
#endif
