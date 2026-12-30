/* Local Concept viewport, shared by the race loop and the window. */
#ifndef PORT_FLIGHT_H
#define PORT_FLIGHT_H
#ifdef __cplusplus
extern "C" {
#endif

/* Nonnegative values of seek select a section by its race number. */
enum { FLIGHT_OPENING = -3, FLIGHT_HOME = -2, FLIGHT_FREE = -1 };

typedef struct FlightSegment {
    float x, z, endX, endZ;
    int section;
} FlightSegment;

/* Model names are embedded in each object. Their addresses identify an
   instance even if several objects have the same label. For road faces
   model is NULL and face indexes the track's face array. */
typedef struct FlightHit {
    const char *model;
    int face, sky, palette;
    float depth;
} FlightHit;

typedef struct FlightSelection {
    FlightHit hit;
    char name[32], detail[80], motion[80], trigger[96], material[80];
    int vertices, faces, section, visible;
    float centre[3], radius, phase, duration;
} FlightSelection;

typedef struct PortFlight {
    FlightSegment *map;
    float midX, midZ, span;
    int inspector, hideScene, hideSky, hideRoad;
    int menu, available, request, active, hidden, opening;
    int forward, back, left, right, rise, fall, fast;
    int panLeft, panRight, panUp, panDown;
    float mouseX, mouseY;
    int seek, section, count;
    float x, y, z, yaw, pitch, speed;
    const char *name;
    /* Console coordinates within the presented picture. */
    float pictureX, pictureY, width, height, columns, lines;
    float pickX, pickY;
    int pick, picking, focus;
    FlightHit nearest;
    FlightSelection selected;
    int outlined;
    float x0, y0, x1, y1;
} PortFlight;

extern PortFlight portFlight;
void PortFlightRelease(void);

#ifdef __cplusplus
}
#endif
#endif
