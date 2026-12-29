/* Where the port keeps its files (folder.h).

   The usual folder is the system's for a program's data (SDL_GetPrefPath: %APPDATA%\Psygnosis\WipeoutXL on Windows,
   ~/Library/Application Support/Psygnosis/WipeoutXL on macOS, ~/.local/share/Psygnosis/WipeoutXL on Linux). It
   cannot always be had: Windows gives none when AppData was moved to a drive that is gone, or when Psygnosis in it
   is a file, a link to a folder that is gone or not the player's to write; and one it gives may still not be
   writable. The game then takes the first of these it can write:
     Windows: the program's folder (where the versions before put the discs and the memory cards when there was no
     usual folder, started from the Explorer), then %LOCALAPPDATA%\Psygnosis\WipeoutXL;
     everywhere: WipeoutXL in the user's home folder.

   With a file portable.txt beside the program (beside the .app on macOS, beside the .AppImage on Linux) its folder
   comes before all of these: the game is portable, everything it writes in one folder. */
#include <SDL3/SDL.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>

#include "folder.h"
#include "platform.h"
#include "settings.h"

static char folder[1024];
static char note[2400];
static int usual, lost, portable, refused;
static char savesNote[1400];

#ifdef _WIN32
#define SEPARATOR "\\"
#else
#define SEPARATOR "/"
#endif

static int IsSeparator(char c)
{
    return c == '/' || c == SEPARATOR[0];
}

/* What a folder's path lacks before a name can follow it. */
static const char *Separator(const char *path)
{
    size_t length = strlen(path);

    return length && !IsSeparator(path[length - 1]) ? SEPARATOR : "";
}

int PortFolderWritable(const char *path)
{
    char test[1100];
    FILE *file;

    if (SDL_snprintf(test, sizeof(test), "%s%swipeoutxl.tmp", path, Separator(path)) >= (int)sizeof(test)) {
        errno = ENAMETOOLONG;
        return 0;
    }
    SDL_CreateDirectory(path);
    /* fopen, as the settings, the memory cards and the discs are written: before Windows 10 1903 it cannot open a
       folder with an accented name that SDL could */
    file = fopen(test, "wb");
    if (!file) {
        return 0;
    }
    fclose(file);
    remove(test);
    return 1;
}

/* Takes a folder (in `parent`, "" for itself) when it can be written. */
static int Take(const char *parent, const char *name)
{
    if (!parent || !parent[0]) {
        return 0;
    }
    SDL_snprintf(folder, sizeof(folder), "%s%s%s", parent, Separator(parent), name);
    return PortFolderWritable(folder);
}

/* The folder the program is in, as the player sees it; a separator at its end. */
static void ProgramFolder(char *out, size_t size)
{
    const char *base = SDL_GetBasePath(), *image = SDL_getenv("APPIMAGE"), *mounted = SDL_getenv("APPDIR");
    const char *end;

    if (!base) {
        base = "";
    }
    end = strstr(base, ".app/Contents/");
    if (image && mounted && mounted[0] && !strncmp(base, mounted, strlen(mounted))) {
        /* an AppImage runs from where it is mounted (and the variables may be another's, that started this) */
        base = image;
        end = image + strlen(image);
    }
    if (!end) {
        SDL_strlcpy(out, base, size);
        return;
    }
    while (end > base && end[-1] != '/') {
        end--; /* (less the .app's or the .AppImage's own name) */
    }
    SDL_snprintf(out, size, "%.*s", (int)(end - base), base);
}

static int TakePortable(void)
{
#if !defined(PORT_MOBILE) && !defined(__EMSCRIPTEN__)
    char program[1024], file[1100];

    ProgramFolder(program, sizeof(program));
    SDL_snprintf(file, sizeof(file), "%sportable.txt", program);
    if (!program[0] || !SDL_GetPathInfo(file, NULL)) {
        return 0;
    }
    if (Take(program, "")) {
        return 1;
    }
    refused = 1;
    SDL_snprintf(note, sizeof(note),
                 "portable.txt is beside the program, but its folder, %s, cannot be written (%s): the usual folder is "
                 "used.", program, strerror(errno));
#endif
    return 0;
}

static int TakeAnother(void)
{
#ifdef SDL_PLATFORM_WINDOWS
    if (Take(SDL_GetBasePath(), "") || Take(SDL_getenv("LOCALAPPDATA"), "Psygnosis\\WipeoutXL" SEPARATOR)) {
        return 1;
    }
#endif
    return Take(SDL_GetUserFolder(SDL_FOLDER_HOME), "WipeoutXL" SEPARATOR);
}

/* The usual folder can be read but not written: its settings and memory cards go on in the other one. */
static void BringOver(const char *from)
{
    static const char *const names[] = {"wipeoutxl.ini", "memcard0.mcr", "memcard1.mcr"};
    char path[1100];
    size_t i, size;
    void *data;

    for (i = 0; i < SDL_arraysize(names); i++) {
        SDL_snprintf(path, sizeof(path), "%s%s", folder, names[i]);
        if (SDL_GetPathInfo(path, NULL)) {
            continue; /* (from an earlier start) */
        }
        SDL_snprintf(path, sizeof(path), "%s%s", from, names[i]);
        data = SDL_LoadFile(path, &size);
        if (data) {
            SDL_snprintf(path, sizeof(path), "%s%s", folder, names[i]);
            SDL_SaveFile(path, data, size);
            SDL_free(data);
        }
    }
}

const char *PortDataFolder(void)
{
    char problem[1200];
    char *path;
    size_t said;

    if (folder[0]) {
        return folder;
    }
    if ((portable = TakePortable())) {
        return folder;
    }
    said = strlen(note);
    path = SDL_GetPrefPath("Psygnosis", "WipeoutXL");
    usual = Take(path, "");
    if (!usual) {
        if (path) {
            SDL_snprintf(problem, sizeof(problem), "The usual folder, %s, cannot be written (%s)", path, strerror(errno));
        } else {
            SDL_snprintf(problem, sizeof(problem), "The system gave no folder for the game's files (%s)", SDL_GetError());
        }
        if (TakeAnother()) {
            if (path) {
                BringOver(path);
            }
            SDL_snprintf(note + said, sizeof(note) - said, "%s%s: they are kept in %s instead.", said ? " " : "",
                         problem, folder);
        } else {
            lost = 1;
            SDL_strlcpy(folder, path ? path : "./", sizeof(folder));
            SDL_snprintf(note + said, sizeof(note) - said,
                         "%s%s, nor can any other: settings and saves will be lost when the game ends.",
                         said ? " " : "", problem);
        }
    }
    SDL_free(path);
    return folder;
}

const char *PortDataFolderNote(void)
{
    PortDataFolder();
    return note;
}

int PortDataFolderLost(void)
{
    PortDataFolder();
    return lost;
}

int PortPortable(void)
{
    PortDataFolder();
    return portable;
}

int PortPortableRefused(void)
{
    PortDataFolder();
    return refused;
}

const char *PortSavesFolder(void)
{
    static char saves[1040];

    if (!portSettings.saveDir[0]) {
        return PortDataFolder();
    }
    SDL_snprintf(saves, sizeof(saves), "%s%s", portSettings.saveDir, Separator(portSettings.saveDir));
    if (!PortFolderWritable(saves)) {
        SDL_snprintf(savesNote, sizeof(savesNote),
                     "The saves folder, %s, cannot be written (%s): the settings folder's saves are in use.",
                     portSettings.saveDir, strerror(errno));
        return PortDataFolder();
    }
    return saves;
}

const char *PortSavesFolderNote(void)
{
    return savesNote;
}

const char *PortTracksFolder(void)
{
    static char path[sizeof(folder) + sizeof("tracks")];
    const char *chosen = SDL_getenv("WIPEOUT_TRACK_DIR");

    if (chosen) return chosen;
    if (SDL_getenv("WIPEOUT_HIDDEN") || PortDataFolderLost()) return "";
    SDL_snprintf(path, sizeof(path), "%stracks", PortDataFolder());
    return path;
}

void PortDiscsFolder(char *out, size_t size)
{
    const char *chosen = portSettings.discDir;

    if (chosen[0] && !PortFolderWritable(chosen)) {
        SDL_Log("The unpacked discs' folder, %s, cannot be written (%s): the settings folder is used.", chosen,
                strerror(errno));
        chosen = "";
    }
    if (!chosen[0]) {
        chosen = PortDataFolder();
    }
    SDL_snprintf(out, size, "%s%sdiscs/", chosen, Separator(chosen));
}

/* ---- paths in the settings file ---- */

/* How much of path is the data folder's (0: it is not in it). */
static size_t Inside(const char *path)
{
    const char *base = PortDataFolder();
    size_t i;

    for (i = 0; path[i] && base[i]; i++) {
        if (IsSeparator(path[i]) && IsSeparator(base[i])) {
            continue;
        }
#ifdef _WIN32
        if (SDL_tolower((unsigned char)path[i]) == SDL_tolower((unsigned char)base[i])) {
            continue; /* (d:\ for D:\) */
        }
#endif
        if (path[i] != base[i]) {
            return 0;
        }
    }
    /* (the folder itself may be written without the separator) */
    return !base[i] || (!path[i] && !base[i + 1]) ? i : 0;
}

void PortPathStored(const char *path, char *out, size_t size)
{
    size_t length = path[0] ? Inside(path) : 0;

    if (usual || !length) {
        SDL_strlcpy(out, path, size);
        return;
    }
    for (path += length; IsSeparator(*path); path++) {
    }
    SDL_strlcpy(out, *path ? path : ".", size);
#ifdef _WIN32
    for (; *out; out++) {
        if (*out == '\\') {
            *out = '/';
        }
    }
#endif
}

void PortPathUsed(const char *stored, char *out, size_t size)
{
    const char *base = PortDataFolder();

    if (usual || !stored[0] || stored[0] == '/' || stored[0] == '\\' || stored[1] == ':' || strstr(stored, "://")) {
        SDL_strlcpy(out, stored, size);
        return;
    }
    SDL_snprintf(out, size, "%s%s", base, strcmp(stored, ".") ? stored : "");
#ifdef _WIN32
    for (; *out; out++) {
        if (*out == '/') {
            *out = '\\';
        }
    }
#endif
}
