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
    float centre[3], radius;
} FlightSelection;

enum { FLIGHT_CLIPS = 128, FLIGHT_SAMPLES = 129 };

typedef struct FlightClip {
    const char *model;
    char label[48];
    int order;
} FlightClip;

typedef struct FlightPose {
    double position[3], rotation[3]; /* XYZ, rotation converted to degrees for the UI */
    int visible;
} FlightPose;

/* Only the preview clock and orbit camera belong to this workspace.
   The live race, its triggers and the free camera stay where they were. */
typedef struct FlightStudio {
    const char *request, *model;
    int playing, loop, path, length, count, vertices, faces;
    double frame, speed;
    int sky, follow;
    double offset[3];
    float yaw, pitch, zoom, shift;
    char motion[80], trigger[96];
    int *keys;
    FlightPose samples[FLIGHT_SAMPLES], pose;
    double centre[3], radius, meshCentre[3], meshRadius;
    float route[FLIGHT_SAMPLES+1][3]; /* projected path and live pivot, with camera depth */
} FlightStudio;

typedef struct PortFlight {
    FlightSegment *map;
    FlightStudio studio;
    FlightClip clips[FLIGHT_CLIPS];
    int clipCount;
    float midX, midZ, span;
    int inspector, hideScene, hideSky, hideRoad;
    int menu, available, request, active, hidden, opening;
    int forward, back, left, right, rise, fall, fast;
    int panLeft, panRight, panUp, panDown;
    float mouseX, mouseY;
    int seek, section, count;
    float x, y, z, yaw, pitch, speed, zoom;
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
void PortFlightStep(int direction, int key);
void PortFlightToggle(void);
void PortFlightResetView(void);

#ifdef __cplusplus
}
#endif
#endif
