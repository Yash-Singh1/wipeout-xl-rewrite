/* Smooth track detail: the track's textures at one quality at every distance.

   The game keeps three versions of each of the track's textures (one 32x32 tile, 2x2 of them and 4x4 of them) and
   draws a whole section of the track with one version, by how far away the section is. A row of the road that
   changes its version does so in one picture: a line where blurry turns to sharp moves towards the camera. The port
   draws every row from the finest version instead, put together as one picture per texture (gpu.h's
   GpuSetTrackTexture) and filtered down as far as it is away. */
#ifndef TRACKDETAIL_H
#define TRACKDETAIL_H

#include <stdint.h>

/* Which part of which texture a packet of the track draws: size x size eighths of the face, x, y from its first
   corner. */
typedef struct TrackTile {
    int texture, mirrored;
    int x, y, size;
} TrackTile;

/* The tile of the packet whose words after the tag are w; 0 when it is not one of the track's, or the detail is to
   change as on the console (the setting is off). */
int TrackDetailFind(const uint32_t *w, TrackTile *out);
/* Before the tiles found are drawn: the textures that changed since (another track, HD textures) are made again. */
void TrackDetailUpdate(void);

#endif
