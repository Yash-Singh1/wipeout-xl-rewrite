/* Where the port keeps its files (folder.c): the settings, the memory cards, the unpacked discs, the recordings and
   the log. Every such path is decided here. */
#ifndef PORT_FOLDER_H
#define PORT_FOLDER_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* The folder of the settings and, unless the player chose others, of everything else; a separator at its end.
   Decided at the first call. */
const char *PortDataFolder(void);
/* Why it is not the usual one, for the log and the debug console ("" when it is). */
const char *PortDataFolderNote(void);
/* No folder could be written: what the game saves is lost when it ends. */
int PortDataFolderLost(void);
/* Portable: portable.txt is beside the program, whose folder is then the data folder; and whether it is there but the
   folder cannot be written (the usual one is used). */
int PortPortable(void);
int PortPortableRefused(void);

/* The memory cards' folder, a separator at its end: the settings' (save_dir), else the data folder. */
const char *PortSavesFolder(void);
/* Why it is not the settings' ("" when it is). */
const char *PortSavesFolderNote(void);

/* The folder of the unpacked discs, a separator at its end: discs in the settings' (disc_dir), else in the data
   folder. */
void PortDiscsFolder(char *out, size_t size);

/* The optional Concept tracks folder. An empty override disables discovery. */
const char *PortTracksFolder(void);

/* Whether files can be written in a folder (made when it is not there). */
int PortFolderWritable(const char *path);

/* A path as the settings file has it, and back: where the data folder is not the usual one, the paths in it are
   written from there ("roms/disc.cue"), so that they hold when it is moved or its drive gets another letter. */
void PortPathStored(const char *path, char *out, size_t size);
void PortPathUsed(const char *stored, char *out, size_t size);

#ifdef __cplusplus
}
#endif

#endif
