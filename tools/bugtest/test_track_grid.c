/* A far corner can wrap across the free camera even on a high-detail section. */
#include <assert.h>
#include "../../game/src/trackdraw.c"

static TrackData data;
TrackData *track = &data;
static int tracing, farView = 1;
int PortFarViewEnabled(void) { return farView; }
int PortTracing(void) { return tracing; }

int main(void)
{
    Face face = {.vertex = {0, 1, 2, 3}};
    VECTOR vertices[4] = {{15069, 9290, 60196}, {14680, 9656, 60415},
                          {14175, 9699, 59057}, {14607, 9333, 58948}};
    int x[4], y[4], z[4], axis;
    data.vertices = vertices;

    /* Karman Line above the solar bank. The face straddles x = 32767. */
    gridCamera[0] = 18092;
    gridCamera[1] = 8202;
    gridCamera[2] = -61732;
    assert(!LoadGridCorners(&face, x, y, z));
    tracing = 1;
    assert(LoadGridCorners(&face, x, y, z));
    assert(x[1] == 32772 && x[2] == 32267);
    tracing = 0;
    farView = 0;
    assert(LoadGridCorners(&face, x, y, z));
    farView = 1;

    memset(gridCamera, 0, sizeof gridCamera);
    memset(vertices, 0, sizeof vertices);
    for (axis = 0; axis < 3; axis++) {
        gridCamera[axis] = 32767;
        assert(LoadGridCorners(&face, x, y, z));
        gridCamera[axis]++;
        assert(!LoadGridCorners(&face, x, y, z));
        gridCamera[axis] = -32768;
        assert(LoadGridCorners(&face, x, y, z));
        gridCamera[axis]--;
        assert(!LoadGridCorners(&face, x, y, z));
        gridCamera[axis] = 0;
    }
    return 0;
}
