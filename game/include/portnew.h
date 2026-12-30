/* Port: the port's own tracks' moving scenery (portnew.c). */
#ifndef PORTNEW_H
#define PORTNEW_H

void PortFlightDrawModel(void);
int PortFlightFrame(TrackCamera *camera, TrackData *road, TrackSection *home);
void PortNewSceneInit(Object **prm, int prmCount);
void PortNewSceneRestart(void);
void PortNewSceneUpdate(int tick);

#endif
