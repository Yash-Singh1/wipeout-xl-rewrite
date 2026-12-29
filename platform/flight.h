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
} PortFlight;

extern PortFlight portFlight;
void PortFlightRelease(void);

#ifdef __cplusplus
}
#endif
#endif
