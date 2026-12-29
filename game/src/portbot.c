/* Port: a player for the track tests (WIPEOUT_BOT, tools/tracks/drive.py). It drives the player's own ship by the
   pad alone, as a person would: it looks a little way ahead, steers late by a person's reaction time, and uses the
   airbrakes where steering isn't enough. The autopilot can't tell how hard a track is, as it can't leave its line or
   touch a wall. Not part of the game. */
#include "functions.h"
#include "control.h"
#include "track.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

extern int ownShip;
extern int shipDamage[];
extern int checkTimer;
extern short playerPosition;

#define DELAY_MAX 16

static int   mode = -1;      /* -1: not looked at yet; 0: off */
static float skill = 1.0f;   /* how far ahead it looks, in parts of the usual */
static int   delay = 5;      /* frames from seeing to steering */
static int   takesForks;     /* takes the second ways */
static float brakeAt = 190.0f; /* the angle past which it holds an airbrake */
static float easeAt = 640.0f; /* and lets the thrust go */
static int   branch = -1;    /* first section of one requested branch, or -1 for all */
static int   reviewLine;
static int   stripStart = -1, stripEnd = -1;
static FILE *record;

static void Begin(void)
{
    const char *value = getenv("WIPEOUT_BOT"), *path = getenv("WIPEOUT_BOT_LOG");

    mode = value && *value && *value != '0';
    if (!mode) {
        return;
    }
    sscanf(value, "%f,%d,%d,%f,%f", &skill, &delay, &takesForks, &brakeAt, &easeAt);
    if (getenv("WIPEOUT_BOT_BRANCH")) {
        reviewLine = 1;
        branch = atoi(getenv("WIPEOUT_BOT_BRANCH"));
    }
    if (getenv("WIPEOUT_BOT_STRIP")) {
        sscanf(getenv("WIPEOUT_BOT_STRIP"), "%d,%d", &stripStart, &stripEnd);
    }
    if (delay < 0) delay = 0;
    if (delay >= DELAY_MAX) delay = DELAY_MAX - 1;
    record = path && *path ? fopen(path, "w") : NULL;
}

/* The next section along the road the ship is on. */
static TrackSection *After(TrackSection *section)
{
    /* Both ends carry a junction pointer. Taking it on the merge sends
       the look-ahead back down the branch the pilot just left. */
    if (takesForks && section->junction.ptr != (TrackSection *)-1 &&
        (section->junction.ptr->flags & TRACK_JUNCTION_START) &&
        (branch < 0 || section->junction.ptr->secNo == branch)) {
        return section->junction.ptr;
    }
    return section->nextSection.ptr;
}

/* Line up on the correct side before the opening. The kit puts the
   auxiliary lane to the left. This changes only the pad's aiming point. */
static float AimOffset(TrackSection *section)
{
    int i;

    if (section->secNo >= stripStart && section->secNo <= stripEnd) return -950.0f;
    for (i = 0; i < 5; i++) {
        TrackSection *way = section->junction.ptr;
        if (way != (TrackSection *)-1 && (way->flags & TRACK_JUNCTION_START)) {
            return way->secNo == branch ? -1000.0f : 1000.0f;
        }
        section = section->nextSection.ptr;
    }
    return 0.0f;
}

/* The pad for this frame. */
ControlInput *PortBotControl(ShipData *ship, ControlInput *pad)
{
    static ControlInput made;
    static float        seen[DELAY_MAX];
    static int          at, frame;
    TrackSection       *section, *next;
    float               x, y, z, dx, dz, left, piece, part, noseX, noseZ, angle, speed, wanted;
    int                 i;

    if (mode < 0) {
        Begin();
    }
    if (!mode) {
        return pad;
    }
    frame++;
    made = *pad;
    made.buttons = made.pressed = 0;
    speed = sqrtf((float)ship->vpivot.vx * ship->vpivot.vx + (float)ship->vpivot.vz * ship->vpivot.vz) / 64.0f;
    /* the point to aim at: the middle of the road some way ahead */
    section = ship->nearTrkSect;
    next = After(section);
    x = (float)ship->ppivot.vx;
    z = (float)ship->ppivot.vz;
    left = (3500.0f + speed * 11.0f) * skill;
    dx = (float)(next->centre.vx - section->centre.vx);
    dz = (float)(next->centre.vz - section->centre.vz);
    piece = sqrtf(dx * dx + dz * dz) + 1.0f;
    left += ((x - section->centre.vx) * dx + (z - section->centre.vz) * dz) / piece;
    for (i = 0; i < 40; i++) {
        next = After(section);
        dx = (float)(next->centre.vx - section->centre.vx);
        dz = (float)(next->centre.vz - section->centre.vz);
        piece = sqrtf(dx * dx + dz * dz) + 1.0f;
        if (left <= piece) {
            break;
        }
        left -= piece;
        section = next;
    }
    part = left / piece;
    if (reviewLine) {
        float offset = AimOffset(section);
        x -= offset * dz / piece;
        z += offset * dx / piece;
    }
    dx = section->centre.vx + dx * part - x;
    dz = section->centre.vz + dz * part - z;
    noseX = (float)ship->unitVecNose.vx;
    noseZ = (float)ship->unitVecNose.vz;
    angle = atan2f(noseX * dz - noseZ * dx, noseX * dx + noseZ * dz) * 2048.0f / 3.14159265f; /* left is positive */
    at = (at + 1) % DELAY_MAX;
    seen[at] = angle;
    angle = seen[(at + DELAY_MAX - delay) % DELAY_MAX];
    /* the turn that would bring the nose there in a third of a second */
    wanted = angle * 64.0f / 9.0f;
    if (wanted > ship->vhdg + ship->headingInc / 2) {
        made.buttons |= CONTROL_LEFT;
    } else if (wanted < ship->vhdg - ship->headingInc / 2) {
        made.buttons |= CONTROL_RIGHT;
    }
    if (angle > brakeAt) made.buttons |= CONTROL_LEFT_BRAKE;
    if (angle < -brakeAt) made.buttons |= CONTROL_RIGHT_BRAKE;
    if (ship->updateCount < 40 && fabsf(angle) < easeAt) {
        made.buttons |= CONTROL_THRUST;
    }
    if (ship->weapon && frame % 90 == 0) {
        made.buttons |= CONTROL_DITCH;
        made.pressed |= CONTROL_DITCH;
    }
    y = (float)ship->ppivot.vy;
    if (record) {
        fprintf(record, "%d %d %d %d %d %d %d %d %d %.0f %.0f %.0f %.0f %x\n", frame, ship->lap, ship->nearTrkSect->secNo,
                (int)speed, shipDamage[ownShip], playerPosition, checkTimer, (int)ship->updateCount, ship->attr, x, y, z, angle,
                made.buttons);
        fflush(record);
    }
    return &made;
}
