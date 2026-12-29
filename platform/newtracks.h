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
    uint8_t *file;          /* the parts, unpacked */
    const uint8_t *parts[TRACK_PARTS];
    size_t sizes[TRACK_PARTS];
} NewTrack;

int NewTrackCount(void);
const NewTrack *NewTrackOf(int index);

#endif
