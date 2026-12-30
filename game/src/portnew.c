/* Port: the port's own tracks (tools/tracks makes them, platform/newtracks.c keeps them, platform/original.c gives them
   to the game in Talon's Reach's slot, as the original Wipeout's: portorig.c). Here: how their scenery moves.

   A track's file lists what moves (tools/tracks/kit/files.py, Motion): models that turn, go through keyed places
   (again and again, or once when the player passes a section), or are seen by turns; and textures whose colours go
   round or whose light flickers, by their palettes in video memory. The race moves them at 30 ticks a second. */
#include "functions.h"
#include "../../platform/flight.h"
#include "../../platform/psx/psx_io.h"
#include "portnew.h"
#include "portfar.h"
#include "track.h"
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

#define MAX_MOVERS FLIGHT_CLIPS
static Mover movers[MAX_MOVERS];
static int   moverCount, logEvents, sceneTick, sceneCount;
static Object **scene;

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

    scene = prm;
    sceneCount = prmCount;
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

/* Preview and racing evaluate the same curve, including held visibility. */
static FlightPose SampleKeys(const Mover *m, double t)
{
    MotionKey k[4];
    int at, i, smooth;
    for (at = 0; at < m->keyCount - 2 && Key(m, at + 1).frame <= t; at++) {
    }
    for (i = 0; i < 4; i++) {
        int n = at - 1 + i;

        k[i] = Key(m, n < 0 ? 0 : n >= m->keyCount ? m->keyCount - 1 : n);
    }
    smooth = m->a;
#define AT(field) Between(k[0].field, k[1].field, k[2].field, k[3].field, k[0].frame, k[1].frame, k[2].frame, k[3].frame, t, smooth)
    FlightPose pose = {{AT(x), AT(y), AT(z)}, {AT(pitch), AT(heading), AT(roll)}, k[1].seen};
#undef AT
    return pose;
}

static void ApplyPose(Mover *m, FlightPose p)
{
    SetSkeletonPosition(m->object->skeleton, (int)lround(p.position[0]), (int)lround(p.position[1]), (int)lround(p.position[2]));
    Turn(m->object->skeleton, p.rotation[1], p.rotation[0], p.rotation[2]);
    Show(m, p.visible);
}

static void FollowKeys(Mover *m, int tick)
{
    int last = Key(m, m->keyCount - 1).frame, first = Key(m, 0).frame;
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
    ApplyPose(m, SampleKeys(m, t));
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

    sceneTick = tick;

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

/* Read the live scene, never advance a trigger on behalf of the inspector. */
static void FlightMotion(FlightSelection *s, Object *object)
{
    int i;
    for (i = 0; i < moverCount; i++) {
        Mover *m = &movers[i];
        if (m->kind >= MOVE_CYCLE) {
            if (m->a != s->hit.palette) continue;
            if (m->kind == MOVE_CYCLE) {
                snprintf(s->material, sizeof(s->material), "Palette cycle %d-%d every %d ticks",
                         m->c & 255, m->c >> 8 & 255, m->b);
            } else {
                snprintf(s->material, sizeof(s->material), "Light sequence  %d / %d  (%d ticks per step)",
                         sceneTick / m->b % m->keyCount + 1, m->keyCount, m->b);
            }
            continue;
        }
        if (!object || m->object != object) continue;
        s->faces = m->primitives;
        if (m->kind == MOVE_SPIN) {
            if ((unsigned)m->a >= 3 || !m->b) continue;
            snprintf(s->motion, sizeof(s->motion), "Spin around %c   %+.1f deg/s",
                     "XYZ"[m->a], 10800.0 / m->b);
        } else if (m->kind == MOVE_BLINK) {
            snprintf(s->motion, sizeof(s->motion), "Blink   %.2fs on / %.2fs off", m->a / 30., m->b / 30.);
        } else if (m->kind == MOVE_KEYS) {
            int lap = m->c >> KEY_LAP_SHIFT;
            int event = m->trigger >= 0 || (m->c & KEY_RADIUS);
            snprintf(s->motion, sizeof(s->motion), "%d keys   %s   %s", m->keyCount,
                     m->a ? "Spline" : "Linear", event ? (m->started < 0 ? "Waiting" : "Paused") :
                     (m->c & KEY_LOOP) ? "Loop" : "Once");
            if (m->c & KEY_RADIUS) {
                snprintf(s->trigger, sizeof(s->trigger), "Lap %d, within %d units", lap, m->b);
            } else if (event) {
                int n = snprintf(s->trigger, sizeof(s->trigger), "Section %d", m->trigger);
                if (m->c & KEY_BOTH_ROUTES)
                    n += snprintf(s->trigger + n, sizeof(s->trigger) - n, " or %d", m->b);
                if (lap) snprintf(s->trigger + n, sizeof(s->trigger) - n, " on lap %d", lap);
            }
        }
    }
}

static void FlightInspect(PortFlight *f, TrackData *road)
{
    FlightSelection *s = &f->selected;
    Object *object = NULL;
    int i, picked = f->picking;

    if (picked) {
        memset(s, 0, sizeof(*s));
        s->hit = f->nearest;
    }
    f->picking = f->pick;
    f->pick = 0;
    f->nearest = (FlightHit){0};
    if (!s->hit.depth) return;

    s->section = -1;
    if (s->hit.model) {
        /* Compare instance identity, not text. Scenery may repeat names. */
        for (i = 0; i < sceneCount && !object; i++) {
            for (object = scene[i]; object && object->name != s->hit.model; object = object->next) {}
        }
        if (!object) {
            memset(s, 0, sizeof(*s));
            return;
        }
        snprintf(s->name, sizeof(s->name), "%.16s", object->name);
        s->visible = object->primitiveCount && !(s->hit.sky ? f->hideSky : f->hideScene);
        s->vertices = object->vertexCount;
        s->faces = object->primitiveCount;
        s->radius = object->extent;
        for (i = 0; i < 3; i++) s->centre[i] = object->skeleton->relative.t[i];
    } else {
        Face *face;
        if (s->hit.face < 0 || s->hit.face >= road->faceCount) {
            memset(s, 0, sizeof(*s));
            return;
        }
        face = &road->faces[s->hit.face];
        for (i = 0; i < road->sectionCount; i++) {
            TrackSection *part = &road->sections[i];
            int first = (u_short)part->faceStart;
            if (s->hit.face >= first && s->hit.face < first + part->faceCount) {
                s->section = part->secNo;
                break;
            }
        }
        snprintf(s->name, sizeof(s->name), "%s  %03d",
                 face->flags & PIT_LANE ? "Pit lane" : face->flags & SPEED_UP ? "Speed pad" : face->flags & (WEAPON_GRID_LEFT | WEAPON_GRID_RIGHT) ?
                 "Weapon pad" : face->flags & TRACK_BASE ? "Road" : "Barrier", s->section);
        snprintf(s->detail, sizeof(s->detail), "Face %d   Texture %d", s->hit.face, (unsigned char)face->texture);
        s->visible = !f->hideRoad;
        s->centre[0] = s->centre[1] = s->centre[2] = 0;
        for (i = 0; i < 4; i++) {
            int vertex = (u_short)face->vertex[i];
            if (vertex >= road->vertexCount) continue;
            VECTOR *v = &road->vertices[vertex];
            s->centre[0] += v->vx * .25f;
            s->centre[1] += v->vy * .25f;
            s->centre[2] += v->vz * .25f;
        }
    }
    FlightMotion(s, object);
    if (object) snprintf(s->detail, sizeof(s->detail), "%d vertices   %d faces", s->vertices, s->faces);
    if (picked && logEvents) {
        fprintf(stderr, "track-selection %s  %s  %s  %s\n", s->name, s->motion, s->trigger, s->material);
    }
    if (f->focus && !s->hit.sky) {
        if (object) {
            float distance = fmaxf(1500, 2.6f * s->radius);
            f->x = s->centre[0] - distance * cosf(f->pitch) * sinf(f->yaw);
            f->y = s->centre[1] - distance * sinf(f->pitch);
            f->z = s->centre[2] - distance * cosf(f->pitch) * cosf(f->yaw);
        } else if (s->section >= 0) {
            f->seek = s->section;
        }
    }
    f->focus = 0;
}

/* The library includes dormant race events. Use instance identity throughout,
   so a repeated scenery name still opens the object under the pointer. */
static void FlightLibrary(PortFlight *f)
{
    int i;
    f->clipCount = 0;
    for (i = 0; i < moverCount; i++) {
        Mover *m = &movers[i];
        if (m->object && m->kind <= MOVE_BLINK) {
            int event = m->kind == MOVE_KEYS && (m->trigger >= 0 || (m->c & KEY_RADIUS));
            int order = event ? m->c >> KEY_LAP_SHIFT : 256;
            int at = f->clipCount++;
            while (at && order < f->clips[at-1].order) {
                f->clips[at] = f->clips[at-1];
                --at;
            }
            FlightClip *item = &f->clips[at];
            item->order = order;
            item->model = m->object->name;
            if (event && order)
                snprintf(item->label, sizeof(item->label), "Lap %d", order);
            else if (event)
                snprintf(item->label, sizeof(item->label), "Section %d", m->trigger);
            else
                snprintf(item->label, sizeof(item->label), "%s", m->kind == MOVE_SPIN ? "Spin" :
                         m->kind == MOVE_BLINK ? "Blink" : (m->c & KEY_LOOP) ? "Loop" : "Once");
        }
    }
}

static Object preview;
static Mover *clip;

static FlightPose PreviewPose(double t)
{
    FlightPose pose = { .visible = 1 };
    int i;
    for (i = 0; i < 3; i++) pose.position[i] = preview.skeleton->relative.t[i];
    if (!clip) return pose;
    if (clip->kind == MOVE_KEYS) {
        pose = SampleKeys(clip, t);
        for (i = 0; i < 3; i++) pose.rotation[i] *= 360.0 / 4096;
        if (t < Key(clip, 0).frame) pose.visible = 0;
        if (t >= Key(clip, clip->keyCount-1).frame) pose.visible = Key(clip, clip->keyCount-1).seen;
    } else if (clip->kind == MOVE_SPIN && (unsigned)clip->a < 3 && clip->b) {
        pose.rotation[clip->a] = 360 * (t / clip->b + clip->c / 4096.);
    } else if (clip->kind == MOVE_BLINK) {
        pose.visible = t < clip->a;
    }
    return pose;
}

/* Palette writes are shared by every instance. Seek to the start of the
   current step for arbitrary scrubs, and restore the parked scene on exit. */
static void StudioPalettes(int frame)
{
    for (int i = 0; i < moverCount; i++) {
        const Mover *m = &movers[i];
        if (m->kind == MOVE_CYCLE) CyclePalette(m, frame - frame % m->b);
        if (m->kind == MOVE_FLASH) FlashPalette(m, frame - frame % m->b);
    }
}

static void CloseStudio(FlightStudio *s)
{
    if (s->model) StudioPalettes(sceneTick);
    free(s->keys);
    *s = (FlightStudio){0};
    clip = NULL;
}

static void OpenStudio(FlightStudio *s)
{
    const char *name = s->request;
    FlightSelection info = {0};
    Object *object = NULL;
    double lo[3], hi[3];
    int i, j;

    CloseStudio(s);
    PortFlightRelease();
    if (!name) return;
    for (i = 0; i < sceneCount && !object; i++) {
        for (object = scene[i]; object && object->name != name; object = object->next) {}
    }
    if (!object) return;
    preview = *object;
    s->model = s->request = name;
    s->sky = portFlight.selected.hit.sky && portFlight.selected.hit.model == name;
    s->speed = s->zoom = 1;
    s->loop = 1;
    for (i = 0; i < moverCount; i++) {
        if (movers[i].object == object) clip = &movers[i];
    }
    if (clip) {
        preview.primitiveCount = clip->primitives;
        FlightMotion(&info, object);
        snprintf(s->trigger, sizeof(s->trigger), "%s", info.trigger);
        if (clip->kind == MOVE_KEYS) {
            s->length = Key(clip, clip->keyCount - 1).frame;
            s->keys = calloc(clip->keyCount, sizeof(int));
            if (s->keys) {
                s->count = clip->keyCount;
                for (i = 0; i < s->count; i++) s->keys[i] = Key(clip, i).frame;
            }
            snprintf(s->motion, sizeof(s->motion), "%d keys    %s", clip->keyCount, clip->a ? "Catmull-Rom" : "Linear");
        } else {
            s->length = clip->kind == MOVE_BLINK ? clip->a + clip->b : (int)fmin(2147483647., fabs((double)clip->b));
            snprintf(s->motion, sizeof(s->motion), "%s", info.motion);
        }
    }
    if (!clip && portFlight.selected.hit.model == name) {
        FlightSelection *selection = &portFlight.selected;
        for (i = 0; i < moverCount; i++) {
            const Mover *m = &movers[i];
            if (m->kind < MOVE_CYCLE || selection->hit.palette != m->a) continue;
            int steps = m->kind == MOVE_FLASH ? m->keyCount : (m->c >> 8) - (m->c & 255) + 1;
            s->length = (int)fmin(2147483647., (double)steps * m->b);
            snprintf(s->motion, sizeof(s->motion), "%s    %d steps", m->kind == MOVE_FLASH ? "Light sequence" : "Palette cycle", steps);
        }
    }
    s->vertices = preview.vertexCount;
    s->faces = preview.primitiveCount;
    /* A hinge or engine nozzle may be far from the middle of the
       geometry. Frame the mesh in follow mode, retaining its real pivot
       when viewing the whole path. */
    for (i = 0; i < preview.vertexCount; i++) {
        SVECTOR v = preview.vertices[i];
        double xyz[] = {v.vx, v.vy, v.vz};
        for (j = 0; j < 3; j++) {
            if (!i || xyz[j] < lo[j]) lo[j] = xyz[j];
            if (!i || xyz[j] > hi[j]) hi[j] = xyz[j];
            s->meshCentre[j] = (lo[j] + hi[j]) * .5;
        }
    }
    for (i = 0; i < preview.vertexCount; i++) {
        SVECTOR v = preview.vertices[i];
        double x = v.vx-s->meshCentre[0], y = v.vy-s->meshCentre[1], z = v.vz-s->meshCentre[2];
        s->meshRadius = fmax(s->meshRadius, sqrt(x*x+y*y+z*z));
    }
    s->playing = s->length > 0;
    for (i = 0; i < FLIGHT_SAMPLES; i++) {
        FlightPose p = PreviewPose(s->length * (double)i / (FLIGHT_SAMPLES-1));
        s->samples[i] = p;
        for (j = 0; j < 3; j++) {
            if (!i || p.position[j] < lo[j]) lo[j] = p.position[j];
            if (!i || p.position[j] > hi[j]) hi[j] = p.position[j];
        }
    }
    for (i = 0; i < 3; i++) {
        s->centre[i] = (lo[i] + hi[i]) * .5;
        s->radius = hypot(s->radius, (hi[i] - lo[i]) * .5);
    }
    /* A stationary camera reveals the translation even on picked models. */
    s->path = s->radius > 1 && s->length > 0;
    s->follow = !s->path;
    PortFlightResetView();
    if (logEvents) fprintf(stderr, "studio-open %.16s %d %d\n", name, s->length, s->count);
}

/* Draw a private transform through the game's full precision projector.
   No writes to the live skeleton, trigger state, or race camera. */
void PortFlightDrawModel(void)
{
    FlightStudio *s = &portFlight.studio;
    double a = s->yaw, b = s->pitch, ca = cos(a), sa = sin(a), cb = cos(b), sb = sin(b);
    double orbit[3][3] = {{ca, 0, -sa}, {-sa*sb, cb, -ca*sb}, {sa*cb, sb, ca*cb}};
    Skeleton local = {0};
    PortView view = {0};
    double distance = s->sky ? 0 : fmax(64., s->meshRadius) * 2.85 / s->zoom;
    int i, j, k;

    /* The game inflates object->extent by the entire route for culling.
       Fit the actual mesh and projected path, counting each only once. */
    if (!s->follow) {
        double fit = 64;
        for (i = 0; i < FLIGHT_SAMPLES; i++) {
            double q[3] = {0};
            for (j = 0; j < 3; j++)
                for (k = 0; k < 3; k++) q[j] += orbit[j][k] * (s->samples[i].position[k] - s->centre[k]);
            fit = fmax(fit, fmax((fabs(q[0])+s->meshRadius)*1.35, (fabs(q[1])+s->meshRadius)*2.55) - q[2]);
        }
        distance = fit / s->zoom;
    }
    StudioPalettes((int)s->frame);
    s->pose = PreviewPose(s->frame);
    if (clip && clip->kind != MOVE_BLINK) {
        double units = 4096. / 360;
        Turn(&local, s->pose.rotation[1]*units, s->pose.rotation[0]*units, s->pose.rotation[2]*units);
    } else {
        local.relative = preview.skeleton->relative;
    }
    for (i = 0; i < 3; i++) {
        for (k = 0; k < 3; k++) {
            if (!s->follow) view.t[i] += orbit[i][k] * (s->pose.position[k] - s->centre[k]);
            for (j = 0; j < 3; j++) view.m[i][j] += orbit[i][k] * local.relative.m[k][j] / 4096.;
        }
    }
    for (i = 0; i < 3; i++) {
        for (j = 0; j < 3; j++) view.t[i] -= orbit[i][j] * s->offset[j];
    }
    if (s->sky) {
        /* Look out from the sky mesh's origin, including asymmetric caps. */
        for (i = 0; i < 2; i++) {
            for (j = 0; j < 3; j++) view.m[i][j] *= s->zoom;
            view.t[i] *= s->zoom;
        }
    } else if (s->follow) {
        for (i = 0; i < 3; i++)
            for (j = 0; j < 3; j++) view.t[i] -= view.m[i][j] * s->meshCentre[j];
    }
    if (s->path) {
        for (i = 0; i <= FLIGHT_SAMPLES; i++) {
            const FlightPose *p = i == FLIGHT_SAMPLES ? &s->pose : &s->samples[i];
            /* Use the same pivot as the mesh, including any offset
               between its bounding centre and its animation origin. */
            double q[3] = {view.t[0], view.t[1], distance + view.t[2]};
            for (j = 0; j < 3; j++)
                for (k = 0; k < 3; k++) q[j] += orbit[j][k] * (p->position[k] - s->pose.position[k]);
            s->route[i][0] = (float)(q[0] / fmax(q[2], 16));
            s->route[i][1] = (float)(q[1] / fmax(q[2], 16) - s->shift);
            s->route[i][2] = (float)q[2];
        }
    }
    view.t[2] += distance;
    view.t[1] -= view.t[2] * s->shift;
    for (i = 0; i < 3; i++) view.m[1][i] -= view.m[2][i] * s->shift;
    if (s->pose.visible) {
        PortExactDepth(1);
        PortDrawObjectFar(&preview, &view, NULL);
        PortExactDepth(0);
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
            CloseStudio(&f->studio);
            f->clipCount = 0;
            free(f->map);
            f->map = NULL;
            f->active = 0;
            f->selected = (FlightSelection){0};
            f->pick = f->picking = f->focus = f->outlined = 0;
            PortFlightRelease();
            PsxAudioPause(0);
        }
        return 0;
    }
    if (!f->active) {
        saved = *camera;
        position = *camera->camPos;
        rotation = *camera->camPos->super;
        f->active = 1;
        PsxAudioPause(1);
        f->hidden = 0;
        f->hideScene = f->hideRoad = f->hideSky = 0;
        f->inspector = 1;
        FlightMap(f, road);
        FlightLibrary(f);
        f->speed = f->zoom = 1;
        f->name = PortOriginalTrackName(PortOriginalTrack());
        f->count = road->sectionCount;
        f->seek = f->opening ? FLIGHT_OPENING : FLIGHT_HOME;
        f->opening = 0;
    }
    FlightStudio *studio = &f->studio;
    if (studio->request != studio->model) {
        OpenStudio(studio);
        f->pick = f->picking = f->outlined = 0;
    } else if (studio->model && studio->playing && studio->length > 0) {
        studio->frame += studio->speed * 30.0 / (portPal ? 25 : 30);
        if (studio->frame > studio->length) {
            studio->frame = studio->loop ? fmod(studio->frame, studio->length) : studio->length;
            studio->playing = studio->loop;
        }
    }
    if (studio->model) {
        double a = studio->yaw, b = studio->pitch;
        double scale = fmax(64, studio->follow ? studio->meshRadius : studio->radius + studio->meshRadius);
        double speed = scale * dt * (f->fast ? 3 : 1) / studio->zoom;
        double ahead = speed * (f->forward - f->back), right = speed * (f->right - f->left);
        double down = speed * (f->fall - f->rise);
        double level = ahead*cos(b) - down*sin(b);
        studio->offset[0] += right*cos(a) + level*sin(a);
        studio->offset[1] += down*cos(b) + ahead*sin(b);
        studio->offset[2] += level*cos(a) - right*sin(a);
        if (studio->sky) {
            /* Stay inside the panorama even on a sustained key press. */
            double *p = studio->offset;
            double length = hypot(hypot(p[0],p[1]),p[2]);
            double limit = studio->meshRadius * .18;
            if (length > limit)
                for (int i = 0; i < 3; i++) p[i] *= limit / length;
        }
        if (f->hidden) studio->shift = 0;
        if (logEvents && !studio->playing)
            fprintf(stderr, "studio-hold %.16s %.2f\n", studio->model, studio->frame);
        return 1;
    }
    FlightInspect(f, road);
    if (f->seek != FLIGHT_FREE) f->zoom = 1;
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
