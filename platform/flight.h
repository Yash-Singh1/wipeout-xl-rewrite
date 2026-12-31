/* Local track viewport, shared by the race loop and the window. */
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
    int face, sky, palette, sprite;
    float depth;
} FlightHit;

typedef struct FlightSelection {
    FlightHit hit;
    char name[32], detail[80], motion[80], trigger[96], material[80];
    int vertices, faces, section, visible, live;
    float centre[3], radius;
} FlightSelection;

enum { FLIGHT_CLIPS = 128, FLIGHT_SAMPLES = 129 };

typedef struct FlightClip {
    const char *model;
    char label[48], name[40];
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
    int sky, follow, faceOn, material, showInTrack;
    float frontYaw, frontPitch;
    double offset[3];
    float yaw, pitch, zoom, shift, panScale;
    char motion[80], trigger[96];
    int *keys;
    FlightPose samples[FLIGHT_SAMPLES], pose;
    double centre[3], radius, meshCentre[3], meshRadius;
    float route[FLIGHT_SAMPLES+1][3]; /* projected path and live pivot, with camera depth */
} FlightStudio;

typedef struct FlightPoint {
    double xyz[3], at;
    int section;
} FlightPoint;

typedef struct FlightRun {
    FlightPoint *points;
    double distance, length;
    float speed, yaw, pitch;
    int count, active, restart, lap, scrubbing;
    int hasFork, alternate, requested;
} FlightRun;

typedef struct PortFlight {
    FlightRun run;
    int startLine;
    FlightSegment *map;
    FlightStudio studio;
    FlightClip clips[FLIGHT_CLIPS];
    int clipCount;
    float midX, midZ, span;
    int inspector, hideScene, hideSky, hideRoad;
    int menu, available, request, active, hidden, opening, results, paused;
    int frozen, pixels, pinX, pinY;
    const char *source, *description, *modelId;
    int gates, gateSection[6], gateSeconds[6];
    int vertices, faces, objects, sprites, speedPads, weaponPads, pits;
    float length, low, high;
    int forward, back, left, right, rise, fall, fast;
    int panLeft, panRight, panUp, panDown;
    float mouseX, mouseY;
    int seek, section, count, tick;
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
void PortFlightToggleRun(void);
void PortFlightResetView(void);

#ifdef __cplusplus
}
#endif
#endif
