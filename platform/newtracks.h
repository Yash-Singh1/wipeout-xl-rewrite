/* The port's own tracks (newtracks.c), for original.c, which gives them to the game as guests. */
#ifndef PORT_NEWTRACKS_H
#define PORT_NEWTRACKS_H

#include <stddef.h>
#include <stdint.h>

/* What a track's file holds (tools/tracks/kit/files.py, write), in its order. */
enum {
    TRACK_INFO, TRACK_TRV, TRACK_TRF, TRACK_TRS, TRACK_VEW, TRACK_LIBRARY, TRACK_TTF, TRACK_SCENE_TEXTURES,
    TRACK_SKY_TEXTURES, TRACK_SCENE, TRACK_SKY, TRACK_TEX, TRACK_CHECKPOINTS, TRACK_MOTION, TRACK_MENU_MODEL, TRACK_PARTS
};

#define NEW_TRACK_LIMIT 16
/* A dressed track's parts in place of the road's: a stamp of the disc's vertices and faces (TRACK_TRV), for each face
   the disc's face it is, its tile, flags and colour (TRACK_TRF), and each section's reach for scenery (TRACK_TRS). */
#define DRESS_STAMP "DRESS04"
#define DRESS_STAMP_BYTES 16
#define DRESS_FACE_BYTES 8

typedef struct NewTrack {
    char name[32];
    char model[16];         /* its menu model's name */
    char text[48];          /* a line about it, in the menu */
    int shipClass;          /* the class it is raced at: 0 Vector, 1 Venom, 2 Rapier, 3 Phantom */
    int startLine;
    int skyY;
    int pit[2];             /* the sections of the road where a second way leaves it and comes back (0, 0: none) */
    int weather;            /* 0 none, 1 rain, 2 snow */
    uint32_t openingView;   /* section + 1, heading and height for the free camera */
    int order;              /* its place in the menu */
    int dressed;            /* XLD1: a dress for XL's unused track, whose faces are the disc's (original.c) */
    uint8_t *file;          /* the parts, unpacked */
    const uint8_t *parts[TRACK_PARTS];
    size_t sizes[TRACK_PARTS];
} NewTrack;

int NewTrackCount(void);    /* unpacked at the first ask */
int NewTracksOffered(void); /* the menus offer them (the setting, which may change at any time) */
const NewTrack *NewTrackOf(int index);

#endif
