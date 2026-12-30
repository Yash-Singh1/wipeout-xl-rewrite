/* Port: the port's own tracks (tools/tracks makes them, platform/newtracks.c keeps them, platform/original.c gives them
   to the game in Talon's Reach's slot, as the original Wipeout's: portorig.c). Here: how their scenery moves.

   A track's file lists what moves (tools/tracks/kit/files.py, Motion): models that turn, go through keyed places
   (again and again, or once when the player passes a section), or are seen by turns; and textures whose colours go
   round or whose light flickers, by their palettes in video memory. The race moves them at 30 ticks a second. */
#include "functions.h"
#include "../../platform/flight.h"
#include "../../platform/psx/psx_io.h"
#include "portnew.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

extern int       ownShip;
extern ShipData *shipIndex;

enum { MOVE_SPIN = 1, MOVE_KEYS, MOVE_BLINK, MOVE_CYCLE, MOVE_FLASH };

typedef struct MotionKey {
    int frame, x, y, z, heading, pitch, roll, seen;
} MotionKey;

typedef struct Mover {
    int     kind, a, b, c;
    int     trigger;            /* the section that starts it, or -1 */
    int     started;            /* the tick it started at, or -1 */
    int     passed;             /* the player was in that section already at the last tick */
    int     keyCount;
    const unsigned char *keys, *palette;
    Object *object;
    short   primitives;         /* the model's own count (0 in it hides the model) */
} Mover;

#define MAX_MOVERS 128
static Mover movers[MAX_MOVERS];
static int   moverCount, logEvents;

static int Word(const unsigned char *p)
{
    return (int)((unsigned)p[0] | (unsigned)p[1] << 8 | (unsigned)p[2] << 16 | (unsigned)p[3] << 24);
}

static MotionKey Key(const Mover *m, int index)
{
    const unsigned char *p = m->keys + index * 32;
    MotionKey key;

    key.frame = Word(p), key.x = Word(p + 4), key.y = Word(p + 8), key.z = Word(p + 12);
    key.heading = Word(p + 16), key.pitch = Word(p + 20), key.roll = Word(p + 24), key.seen = Word(p + 28);
    return key;
}

static void Show(Mover *m, int seen)
{
    m->object->primitiveCount = seen ? m->primitives : 0;
}

/* Turns a model: heading clockwise from above, pitch its nose up, roll its right side down (4096 a turn). */
static void Turn(Skeleton *skeleton, double heading, double pitch, double roll)
{
    double h = heading * (M_PI / 2048), p = pitch * (M_PI / 2048), r = roll * (M_PI / 2048);
    double ch = cos(h), sh = sin(h), cp = cos(p), sp = sin(p), cr = cos(r), sr = sin(r);
    /* heading after pitch after roll, y growing downward */
    double m[3][3] = {
        {ch * cr + sh * sp * sr, -(ch * sr - sh * sp * cr), sh * cp},
        {-(-cp * sr), cp * cr, -sp},
        {-sh * cr + ch * sp * sr, -(-sh * sr - ch * sp * cr), ch * cp},
    };
    int i, j;

    for (i = 0; i < 3; i++) {
        for (j = 0; j < 3; j++) {
            skeleton->relative.m[i][j] = (short)lround(m[i][j] * 4096);
        }
    }
    skeleton->update = 1;
}

void PortNewSceneInit(Object **prm, int prmCount)
{
    const unsigned char *p = PortNewTrackMotion();
    int count, i, k;

    moverCount = 0;
    logEvents = getenv("WIPEOUT_TRACK_EVENTS") != NULL;
    if (!p) {
        return;
    }
    count = Word(p);
    p += 4;
    for (i = 0; i < count && moverCount < MAX_MOVERS; i++) {
        Mover *m = &movers[moverCount++];
        Object *object;

        memset(m, 0, sizeof(*m));
        m->kind = Word(p + 16), m->a = Word(p + 20), m->b = Word(p + 24), m->c = Word(p + 28);
        m->trigger = Word(p + 32), m->keyCount = Word(p + 36);
        m->keys = p + 40;
        m->palette = m->keys + m->keyCount * 32;
        m->started = -1;
        for (k = 0; k < prmCount && p[0] && !m->object; k++) {
            for (object = prm[k]; object; object = object->next) {
                if (!strncmp(object->name, (const char *)p, 15)) {
                    m->object = object;
                    m->primitives = object->primitiveCount;
                    break;
                }
            }
        }
        p = m->palette + 32;
        if (!m->object && m->kind < MOVE_CYCLE) {
            moverCount--;
        }
    }
    PortNewSceneUpdate(0);
}

/* A value between keys b and c, the curve through a, b, c, d (Catmull-Rom over uneven times), or straight. */
static double Between(double a, double b, double c, double d, double ta, double tb, double tc, double td, double t, int smooth)
{
    double u = tc > tb ? (t - tb) / (tc - tb) : 0, h = tc - tb;
    double sb = tc > ta ? (c - a) / (tc - ta) : 0, sc = td > tb ? (d - b) / (td - tb) : 0;

    if (!smooth) {
        return b + (c - b) * u;
    }
    return (2 * u * u * u - 3 * u * u + 1) * b + (u * u * u - 2 * u * u + u) * h * sb + (-2 * u * u * u + 3 * u * u) * c +
           (u * u * u - u * u) * h * sc;
}

/* A keyed event can wait in its first pose, then run once on a given lap.
   The upper bits are zero for the ordinary repeating section triggers. */
enum { KEY_LOOP = 1, KEY_WAIT = 2, KEY_EARLIER = 4, KEY_RADIUS = 8, KEY_BOTH_ROUTES = 16, KEY_LAP_SHIFT = 8 };

static int AtTrigger(const Mover *m, const ShipData *player)
{
    if (m->c & KEY_RADIUS) {
        /* Distance to the first key also works from a parallel pit lane. */
        MotionKey key = Key(m, 0);
        double dx = player->ppivot.vx - key.x;
        double dy = player->ppivot.vy - key.y;
        double dz = player->ppivot.vz - key.z;
        return dx * dx + dy * dy + dz * dz <= (double)m->b * m->b;
    }
    /* Section triggers do not use the phase field. The builder can put
       the corresponding section on a parallel route there. */
    return player->nearTrkSect && (player->nearTrkSect->secNo == m->trigger ||
           ((m->c & KEY_BOTH_ROUTES) && player->nearTrkSect->secNo == m->b));
}

static void FollowKeys(Mover *m, int tick)
{
    MotionKey k[4];
    int last = Key(m, m->keyCount - 1).frame, first = Key(m, 0).frame, at, i, smooth;
    double t;

    if (m->trigger >= 0 || (m->c & KEY_RADIUS)) {
        const ShipData *player = &shipIndex[ownShip];
        int lap = m->c >> KEY_LAP_SHIFT;
        int here = (!lap || player->lap == lap) && AtTrigger(m, player);

        if (here && !m->passed && (m->started < 0 || (!lap && tick - m->started > last))) {
            m->started = tick;
            if (logEvents) {
                fprintf(stderr, "track-event %d %d %d %.15s\n", player->lap, tick,
                        player->nearTrkSect ? player->nearTrkSect->secNo : -1, (const char *)m->object->name);
            }
        }
        m->passed = here;
        if (m->started < 0 && (m->c & KEY_WAIT) &&
            (player->lap == lap || (player->lap < lap && (m->c & KEY_EARLIER)))) {
            t = first;
        } else if (m->started < 0 || tick - m->started > last) {
            Show(m, 0);
            return;
        } else {
            t = tick - m->started;
        }
    } else {
        t = tick + m->b;
        t = (m->c & KEY_LOOP) && last > 0 ? fmod(t, last) : t < last ? t : last;
    }
    if (t < first) {
        Show(m, 0);
        return;
    }
    for (at = 0; at < m->keyCount - 2 && Key(m, at + 1).frame <= t; at++) {
    }
    for (i = 0; i < 4; i++) {
        int n = at - 1 + i;

        k[i] = Key(m, n < 0 ? 0 : n >= m->keyCount ? m->keyCount - 1 : n);
    }
    smooth = m->a;
#define AT(field) Between(k[0].field, k[1].field, k[2].field, k[3].field, k[0].frame, k[1].frame, k[2].frame, k[3].frame, t, smooth)
    SetSkeletonPosition(m->object->skeleton, (int)lround(AT(x)), (int)lround(AT(y)), (int)lround(AT(z)));
    Turn(m->object->skeleton, AT(heading), AT(pitch), AT(roll));
#undef AT
    Show(m, k[1].seen);
}

/* Restart reuses the loaded scene. Rearm the race events without
   disturbing continuous motion or rereading hidden primitive counts. */
void PortNewSceneRestart(void)
{
    int i;

    for (i = 0; i < moverCount; i++) {
        Mover *m = &movers[i];
        if (m->kind == MOVE_KEYS && (m->trigger >= 0 || (m->c & KEY_RADIUS))) {
            m->started = -1;
            m->passed = 0;
            if (m->c & KEY_WAIT) {
                FollowKeys(m, 0);
            } else {
                Show(m, 0);
            }
        }
    }
}

static void LoadPalette(const Mover *m, const unsigned short *colours)
{
    static u_long words[8];
    RECT rect;

    memcpy(words, colours, 32);
    rect.x = (short)(m->a & 0xFFFF);
    rect.y = (short)(m->a >> 16 & 0xFFFF);
    rect.w = 16;
    rect.h = 1;
    LoadImage(&rect, words);
}

static void CyclePalette(const Mover *m, int tick)
{
    unsigned short colours[16];
    int first = m->c & 255, span = (m->c >> 8 & 255) - first + 1, i;

    if (tick % m->b) {
        return;
    }
    memcpy(colours, m->palette, 32);
    for (i = 0; i < span; i++) {
        memcpy(&colours[first + (i + tick / m->b) % span], m->palette + (first + i) * 2, 2);
    }
    LoadPalette(m, colours);
}

static void FlashPalette(const Mover *m, int tick)
{
    unsigned short colours[16];
    int step, light, i;

    if (tick % m->b) {
        return;
    }
    step = Key(m, tick / m->b % m->keyCount).frame; /* 0 dark, 1 half, 2 lit */
    light = step == 2 ? 256 : step == 1 ? (256 + m->c) / 2 : m->c;
    memcpy(colours, m->palette, 32);
    for (i = 0; i < 16; i++) {
        int c = colours[i];

        if (c & 0x7FFF) {
            int r = (c & 31) * light >> 8, g = (c >> 5 & 31) * light >> 8, b = (c >> 10 & 31) * light >> 8;

            c = (c & 0x8000) | r | g << 5 | b << 10;
            colours[i] = (unsigned short)(c ? c : 0x0421);
        }
    }
    LoadPalette(m, colours);
}

void PortNewSceneUpdate(int tick)
{
    int i;

    for (i = 0; i < moverCount; i++) {
        Mover *m = &movers[i];

        switch (m->kind) {
        case MOVE_SPIN: {
            double turn = m->b ? fmod((double)tick / m->b, 1.0) * 4096 + m->c : m->c;

            Turn(m->object->skeleton, m->a == 1 ? turn : 0, m->a == 0 ? turn : 0, m->a == 2 ? turn : 0);
            break;
        }
        case MOVE_KEYS:
            /* Only ambient motion runs in the viewer. Keep an in-progress
               race event at its current key until the ship can move again. */
            if (portFlight.active && (m->trigger >= 0 || (m->c & KEY_RADIUS))) {
                if (m->started >= 0) m->started++;
            } else {
                FollowKeys(m, tick);
            }
            break;
        case MOVE_BLINK:
            Show(m, (tick + m->c) % (m->a + m->b) < m->a);
            break;
        case MOVE_CYCLE:
            CyclePalette(m, tick);
            break;
        case MOVE_FLASH:
            FlashPalette(m, tick);
            break;
        }
    }
}

static void FlightMap(PortFlight *f, TrackData *road)
{
    int i;
    float left = 1e10f, right = -1e10f, top = -1e10f, bottom = 1e10f;

    f->map = malloc(sizeof(*f->map) * road->sectionCount);
    if (!f->map) return;
    for (i = 0; i < road->sectionCount; i++) {
        TrackSection *s = &road->sections[i], *next = s->nextSection.ptr;
        FlightSegment *line = &f->map[i];

        line->x = s->centre.vx;
        line->z = s->centre.vz;
        line->endX = next->centre.vx;
        line->endZ = next->centre.vz;
        line->section = s->secNo;
        left = fminf(left, line->x);
        right = fmaxf(right, line->x);
        top = fmaxf(top, line->z);
        bottom = fminf(bottom, line->z);
    }
    f->midX = (left + right) / 2;
    f->midZ = (top + bottom) / 2;
    f->span = fmaxf(1, fmaxf(right - left, top - bottom));
}

/* The world uses positive Y down and 4096 units per turn. Restore the
   original skeletons on Play, including the roll of an internal camera. */
int PortFlightFrame(TrackCamera *camera, TrackData *road, TrackSection *home)
{
    static TrackCamera saved;
    static Skeleton position, rotation;
    PortFlight *f = &portFlight;
    const float turn = 6.28318530718f / 4096.0f;
    const float dt = 1.0f / (portPal ? 25 : 30);
    float forward, side, step, co, si, level;
    double nearest = 1e30;
    int i;

    if (!f->request) {
        if (f->active) {
            *camera = saved;
            *camera->camPos = position;
            *camera->camPos->super = rotation;
            camera->camPos->update = camera->camPos->super->update = 1;
            free(f->map);
            f->map = NULL;
            f->active = 0;
            PortFlightRelease();
            PsxAudioPauseMusic(0);
        }
        return 0;
    }
    if (!f->active) {
        saved = *camera;
        position = *camera->camPos;
        rotation = *camera->camPos->super;
        f->active = 1;
        PsxAudioPauseMusic(1);
        f->hidden = 0;
        f->hideScene = f->hideRoad = f->hideSky = 0;
        f->inspector = f->opening;
        FlightMap(f, road);
        f->speed = 1;
        f->name = PortOriginalTrackName(PortOriginalTrack());
        f->count = road->sectionCount;
        f->seek = f->opening ? FLIGHT_OPENING : FLIGHT_HOME;
        f->opening = 0;
    }
    if (f->seek == FLIGHT_OPENING) {
        uint32_t view = PortNewTrackOpeningView();
        int section = (int)(view & 65535) - 1;
        f->seek = FLIGHT_HOME;
        if (section >= 0 && section < road->sectionCount) {
            TrackSection *s = &road->sections[section];
            float height = (view >> 24) * 100;
            f->yaw = ((view >> 16) & 255) * 16 * turn;
            f->pitch = atan2f(height - 2200, 14000);
            f->x = s->centre.vx - 14000 * sinf(f->yaw);
            f->y = s->centre.vy - height;
            f->z = s->centre.vz - 14000 * cosf(f->yaw);
            f->seek = FLIGHT_FREE;
        }
    }
    if (f->seek != FLIGHT_FREE) {
        TrackSection *s = home, *ahead;
        if (f->seek >= 0) {
            for (i = 0; i < road->sectionCount; i++) {
                if (road->sections[i].secNo == f->seek) s = &road->sections[i];
            }
        }
        ahead = s->nextSection.ptr->nextSection.ptr;
        f->x = s->centre.vx;
        f->y = s->centre.vy - (f->seek == FLIGHT_HOME ? 2950 : 1300);
        f->z = s->centre.vz;
        f->yaw = atan2f(ahead->centre.vx - f->x, ahead->centre.vz - f->z);
        f->pitch = f->seek == FLIGHT_HOME ? .18f : .08f;
        f->seek = FLIGHT_FREE;
    }
    f->yaw += f->mouseX * .003f + (f->panRight - f->panLeft) * dt * 1.75f;
    f->pitch += f->mouseY * .003f + (f->panDown - f->panUp) * dt * 1.5f;
    f->mouseX = f->mouseY = 0;
    f->pitch = fminf(1.56f, fmaxf(-1.56f, f->pitch));
    f->yaw = remainderf(f->yaw, 6.28318530718f);
    step = 15000 * f->speed * dt * (f->fast ? 3 : 1);
    forward = (f->forward - f->back) * step;
    side = (f->right - f->left) * step;
    co = cosf(f->yaw);
    si = sinf(f->yaw);
    level = cosf(f->pitch);
    f->x += forward * level * si + side * co;
    f->y += forward * sinf(f->pitch) + (f->fall - f->rise) * step;
    f->z += forward * level * co - side * si;
    for (i = 0; i < road->sectionCount; i++) {
        TrackSection *s = &road->sections[i];
        double x = s->centre.vx - f->x, y = s->centre.vy - f->y, z = s->centre.vz - f->z;
        double distance = x*x + y*y + z*z;
        if (distance < nearest) {
            nearest = distance;
            camera->section = s;
        }
    }
    f->section = camera->section->secNo;
    camera->hdg = (short)(f->yaw / turn);
    camera->pitch = (short)(f->pitch / turn);
    camera->roll = 0;
    SetSkeletonPosition(camera->camPos, -(int)f->x, -(int)f->y, -(int)f->z);
    SetSkeletonDirection(camera->camPos->super, camera->pitch, camera->hdg, 0);
    return 1;
}
