/* Port: the original Wipeout's tracks raced as guests (portorig.c; platform/original.c). */
#ifndef PORTORIG_H
#define PORTORIG_H

#include "menus.h"

void  PortOriginalChoose(int index);
void  PortOriginalRaceBegins(void);
int   PortClassMove(int current, int step, int classCount);
int   PortClassRow(int option);
int   PortOriginalGuestOf(const MenuSelection *selection);
int   PortOriginalClassMenu(MenuSelection *selection, short *trackCount, int draw);
void  PortOriginalMenuRestore(MenuSelection *selection);
void  PortOriginalMenuCheck(ConfigData *config);
char *PortRaceTrackName(short actTrackNum);
void  PortOriginalModelsLoad(void);      /* the original's track models, with the menus' (in its reserve heap) */
Object *PortOriginalModel(int index);    /* ... the model of a WIPEOUT line's track, or NULL */
int   PortOriginalDrawPicture(int index, int x, int y); /* ... or its picture (1 when drawn) */
short PortOriginalLibraryBase(short loaded);
short PortOriginalLibraryPlaced(TexTemplate *tiles, short tileCount, short loaded);
int   PortOriginalLooks(void);         /* the race is on a track of the original Wipeout (its scenery's look) */
int   PortOriginalEightShips(void);    /* ... an arcade race there: eight ships race, as in the original */
void  PortOriginalShipPhysics(ShipData *ship, int number, int shipClass);
int   PortOriginalFitDroid(Object *shape, TrackSection *section);
int   PortOriginalDrawDroid(TrackSection *section, int texture, int mirrored, int tick);
void  PortOriginalPlaceSky(Object *sky);   /* ... a Wipeout 64 track's sky, as it is loaded */
void  Port64Library(int first, int end);   /* a Wipeout 64 track's surface and scenery, as loaded */
void  Port64Scene(Object *object);
int   Port64Lights(int countdown, int advance); /* ... its start lights; 0 when the race has none of them */
void  Port64Sparks(int advance);           /* Qoron IV's rising sparks */
Object *Port64Sky(Object *sky, int section, int forward); /* the sky seen from a section */
Object *Port64ViewSky(Object *sky, TrackCamera *camera);  /* ... and from the track viewer's camera */
int   Port64DroidTurn(int *climb);         /* the rescue droid's turn as it leaves the start */
void  PortOriginalSceneInit(Object **prm, short prmCount, Object *sky);
void  PortOriginalCount(int updateCount);
void  PortOriginalFlightEffects(Object *sky);
void  PortOriginalSceneUpdate(int paused);

#endif
