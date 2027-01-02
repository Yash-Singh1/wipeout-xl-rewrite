/* Port: the port's own tracks' moving scenery (portnew.c). */
#ifndef PORTNEW_H
#define PORTNEW_H

#include "../../platform/flight.h"

/* Native scenery runs at the source game's tick rate. A pose samples the
   motion without running gameplay. Paint receives a private mesh, or
   NULL on close to restore shared VRAM. */
typedef struct FlightEffect {
    const char *label;
    double ticks;
    int stride;
    void (*pose)(Object *, int, FlightPose *);
    void (*paint)(Object *, int);
    int faceOn;
    /* Objects positioned only during drawing need their current track pose. */
    void (*scenePose)(Object *, int, FlightPose *);
    const CVECTOR *light; /* drawn lit, as ships are, and followed along its path */
} FlightEffect;

typedef struct FlightSprite {
    Object model;
    Skeleton pose;
    SVECTOR vertices[4];
    FT4 quad;
} FlightSprite;
void PortFlightSprite(FlightSprite *sprite, int width, int height, const Texture *texture, CVECTOR colour);
void PortFlightSky(Object *sky);
void PortFlightPalette(int x, int y, FlightEffect effect);
void PortFlightEffect(Object *object, FlightEffect effect);
void PortFlightSpinners(Object **objects, int count, int axis, int step);
void PortFlightDrawModel(void);
int PortFlightFrame(TrackCamera *camera, TrackData *road, TrackSection *home);
void PortNewSceneInit(Object **prm, int prmCount);
void PortNewSceneRestart(void);
void PortNewSceneUpdate(int tick);

#endif
