/* The port's own tracks (assets/tracks, made by tools/tracks), in the program: see cmake/embed_tracks.cmake. */
#ifndef PORT_TRACKDATA_H
#define PORT_TRACKDATA_H

#include <stddef.h>

typedef struct PortTrackData {
    const unsigned char *data;
    size_t size;
} PortTrackData;

extern const PortTrackData portTrackData[];
extern const int portTrackDataCount;
extern const PortTrackData portLandmarks[];

#endif
