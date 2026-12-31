/* Port: the port's own tracks (tools/tracks makes them, platform/newtracks.c keeps them, platform/original.c gives them
   to the game in Talon's Reach's slot, as the original Wipeout's: portorig.c). Here: how their scenery moves.

   A track's file lists what moves (tools/tracks/kit/files.py, Motion): models that turn, go through keyed places
   (again and again, or once when the player passes a section), or are seen by turns; and textures whose colours go
   round or whose light flickers, by their palettes in video memory. The race moves them at 30 ticks a second. */
#include "functions.h"
#include "../../platform/flight.h"
#include "../../platform/psx/psx_io.h"
#include "port_widen.h"
#include "portnew.h"
#include "portfar.h"
#include "track.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

extern int       ownShip;
extern ShipData *shipIndex;

enum { MOVE_SPIN = 1, MOVE_KEYS, MOVE_BLINK, MOVE_CYCLE, MOVE_FLASH, MOVE_FLIPBOOK, MOVE_NATIVE };

typedef struct MotionKey {
    int frame, x, y, z, heading, pitch, roll, seen;
} MotionKey;

typedef struct Mover {
    int     kind, a, b, c;
    FlightEffect effect;
    double  spinPeriod;         /* signed frames per turn on the 30 Hz timeline */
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
static Object **scene, *sceneSky;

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

void PortFlightSky(Object *sky)
{
    sceneSky = sky;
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
        if (m->kind == MOVE_SPIN) m->spinPeriod = m->b;
        m->trigger = Word(p + 32), m->keyCount = Word(p + 36);
        m->keys = p + 40;
        int stride = m->kind == MOVE_FLIPBOOK ? 2 * (m->c & 65535) * (m->c >> 16) : 32;
        m->palette = m->keys + m->keyCount * stride;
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

/* XL drives its spinners directly in the race loop. Give each instance
   a clip without rounding its angular velocity to a whole-frame period. */
void PortFlightSpinners(Object **objects, int count, int axis, int step)
{
    for (int i = 0; i < count && moverCount < MAX_MOVERS; i++) {
        Object *object = objects[i];
        movers[moverCount++] = (Mover){
            .kind = MOVE_SPIN, .a = axis, .object = object, .primitives = object->primitiveCount,
            .spinPeriod = 4096.0 * 30 / ((portPal ? 25 : 30) * step)
        };
    }
}

void PortFlightEffect(Object *object, FlightEffect effect)
{
    if (!object || moverCount >= MAX_MOVERS) return;
    for (int i = 0; i < moverCount; i++)
        if (movers[i].object == object) return;
    movers[moverCount++] = (Mover){
        .kind = MOVE_NATIVE, .object = object, .effect = effect, .primitives = object->primitiveCount
    };
}

/* Animated palettes are shared by every polygon using that CLUT. */
void PortFlightPalette(int x, int y, FlightEffect effect)
{
    unsigned clut = (y << 6) | (x >> 4);
    for (int i = 0; i < sceneCount; i++) {
        for (Object *obj = scene[i]; obj; obj = obj->next) {
            Poly p = {.prim = obj->primitives};
            for (int j = 0; j < obj->primitiveCount; j++) {
                int type = p.prim->type, size = PortPrimitiveSize(type);
                if (!size) break;
                if (((type == TypeFT3 || type == TypeGT3) && (u_short)p.ft3->cba == clut) ||
                    ((type == TypeFT4 || type == TypeGT4) && (u_short)p.ft4->cba == clut)) {
                    PortFlightEffect(obj, effect);
                    break;
                }
                p.ptr = (char *)p.ptr + size;
            }
        }
    }
}

/* A billboard has one anchor in the scenery file. Give the inspector
   its actual four corners, independent of the surrounding scenery group. */
void PortFlightSprite(FlightSprite *s, int width, int height, const Texture *t, CVECTOR colour)
{
    s->model = (Object){.vertexCount=4, .vertices=s->vertices, .primitiveCount=1,
                        .primitives=(Primitive *)&s->quad, .skeleton=&s->pose, .extent=(int)hypot(width,height)/2};
    for (int i=0; i<3; i++) s->pose.relative.m[i][i] = 4096;
    for (int i=0; i<4; i++)
        s->vertices[i] = (SVECTOR){(i&1 ? width : -width)/2, (i&2 ? height : -height)/2, 0};
    s->quad = (FT4){.type=TypeFT4, .coords={0,1,2,3}, .tsb=t->tsb, .cba=t->cba, .colour=colour,
                    .u0=t->u0,.v0=t->v0,.u1=t->u1,.v1=t->v1,.u2=t->u2,.v2=t->v2,.u3=t->u3,.v3=t->v3};
}

static FlightSprite selectedSprite;

static Object *FlightInstance(Object *parent, const char *name)
{
    extern Texture *textureTable[];
    FlightHit *hit = &portFlight.selected.hit;
    if (!hit->sprite || hit->model != name) return parent;
    if (hit->face < 0 || hit->face >= parent->primitiveCount) return NULL;
    Poly p = {.prim=parent->primitives};
    for (int i=0; i<hit->face; i++) {
        int size = PortPrimitiveSize(p.prim->type);
        if (!size) return NULL;
        p.ptr = (char *)p.ptr + size;
    }
    if (p.prim->type != TypeTSPR && p.prim->type != TypeBSPR) return NULL;
    SPR *bill = p.spr;
    if ((unsigned)bill->coord >= (unsigned short)parent->vertexCount) return NULL;
    PortFlightSprite(&selectedSprite, bill->width, bill->height, textureTable[bill->texture], bill->colour);
    snprintf(selectedSprite.model.name, 16, "%.8s #%d", name, hit->face);
    SVECTOR v = parent->vertices[bill->coord];
    MATRIX *m = &parent->skeleton->relative;
    for (int i=0; i<3; i++)
        selectedSprite.pose.relative.t[i] = m->t[i] + (int)lround(
            (m->m[i][0]*(double)v.vx + m->m[i][1]*(double)v.vy + m->m[i][2]*(double)v.vz) / 4096.);
    selectedSprite.pose.relative.t[1] += (bill->type == TypeTSPR ? 1 : -1) * bill->height / 2;
    return &selectedSprite.model;
}

/* Some race objects (trains and signal boards) load outside the scene PRM. */
static Object *FlightObject(const char *name)
{
    for (int i = 0; i < moverCount; i++) {
        Object *object = movers[i].object;
        if (object && object->name == name) return object;
    }
    for (int i = 0; i < sceneCount; i++)
        for (Object *object = scene[i]; object; object = object->next)
            if (object->name == name) return FlightInstance(object, name);
    return NULL;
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

/* All instances sample the same frame. Only the indexed pixels change,
   keeping UVs, draw order and the inspector's palette identity intact. */
static void Flipbook(const Mover *m, int tick)
{
    int dest = Word(m->palette);
    RECT rect = {dest & 65535, dest >> 16, m->c & 65535, m->c >> 16};
    int frame = tick / m->b % m->keyCount;
    LoadImage(&rect, (u_long *)(m->keys + frame * rect.w * rect.h * 2));
}

void PortNewSceneUpdate(int tick)
{
    int i;

    sceneTick = tick;

    for (i = 0; i < moverCount; i++) {
        Mover *m = &movers[i];

        switch (m->kind) {
        case MOVE_SPIN: {
            double turn = m->spinPeriod ? fmod(tick / m->spinPeriod, 1.0) * 4096 + m->c : m->c;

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
        case MOVE_FLIPBOOK:
            if (tick % m->b == 0) Flipbook(m, tick);
            break;
        }
    }
}

/* Some 16-byte retail names have leftover non-text bytes at the end. */
static void CleanModelName(char *name)
{
    while (*name >= 32 && (unsigned char)*name < 127) name++;
    *name = 0;
}

/* Read the live scene, never advance a trigger on behalf of the inspector. */
static void FlightMotion(FlightSelection *s, Object *object)
{
    int i;
    for (i = 0; i < moverCount; i++) {
        Mover *m = &movers[i];
        if (m->kind == MOVE_CYCLE || m->kind == MOVE_FLASH || m->kind == MOVE_FLIPBOOK) {
            if (m->a != s->hit.palette) continue;
            if (m->kind == MOVE_CYCLE) {
                snprintf(s->material, sizeof(s->material), "Palette cycle %d-%d every %d ticks",
                         m->c & 255, m->c >> 8 & 255, m->b);
            } else if (m->kind == MOVE_FLIPBOOK) {
                snprintf(s->material, sizeof(s->material), "Flipbook  %d / %d  (%d ticks per frame)",
                         sceneTick / m->b % m->keyCount + 1, m->keyCount, m->b);
            } else {
                snprintf(s->material, sizeof(s->material), "Light sequence  %d / %d  (%d ticks per step)",
                         sceneTick / m->b % m->keyCount + 1, m->keyCount, m->b);
            }
            continue;
        }
        if (!object || m->object != object) continue;
        s->faces = m->primitives;
        if (m->kind == MOVE_NATIVE) {
            if (m->effect.scenePose) {
                FlightPose pose = {0};
                for (int j = 0; j < 3; j++) pose.position[j] = s->centre[j];
                m->effect.scenePose(object, portFlight.tick, &pose);
                for (int j = 0; j < 3; j++) s->centre[j] = pose.position[j];
            }
            s->live = !m->effect.ticks;
            snprintf(s->motion, sizeof(s->motion), "%s", m->effect.label);
        } else if (m->kind == MOVE_SPIN) {
            if ((unsigned)m->a >= 3 || !m->spinPeriod) continue;
            snprintf(s->motion, sizeof(s->motion), "Spin around %c   %+.1f deg/s",
                     "XYZ"[m->a], 10800.0 / m->spinPeriod);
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

/* A dormant lap event has no visible instance. Let the selection borrow
   a private pose until it is cleared, without arming the race trigger. */
static Object *stagedEvent;
static Skeleton eventPose, *parkedSkeleton;

static void RestoreEvent(void)
{
    if (!stagedEvent) return;
    stagedEvent->skeleton = parkedSkeleton;
    stagedEvent->primitiveCount = 0;
    stagedEvent = NULL;
}

/* Billboards can be behind an opening or in a dense stand of trees.
   Zoom from the clear sightline we picked instead of flying into the scenery. */
static void FrameSprite(PortFlight *f, const double centre[3], double radius)
{
    double dx = centre[0] - f->x, dy = centre[1] - f->y, dz = centre[2] - f->z;
    double horizontal = hypot(dx, dz);
    f->pitch = atan2(dy, horizontal);
    f->zoom = fmin(5., fmax(.5, hypot(horizontal, dy) / fmax(650., radius * 3.2)));
    f->yaw = atan2(dx, dz);
    if (f->inspector) f->yaw += atan2(.24, f->zoom * fmax(.4, cos(f->pitch)));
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
    if (stagedEvent && s->hit.model != stagedEvent->name) RestoreEvent();
    if (!s->hit.depth) return;

    s->section = -1;
    if (s->hit.model) {
        /* Compare instance identity, not text. Scenery may repeat names. */
        object = FlightObject(s->hit.model);
        if (!object) {
            memset(s, 0, sizeof(*s));
            return;
        }
        snprintf(s->name, sizeof(s->name), "%.16s", object->name);
        CleanModelName(s->name);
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
    if (object && object == stagedEvent) snprintf(s->motion, sizeof(s->motion), "Event preview");
    if (s->hit.sprite && object) snprintf(s->detail, sizeof(s->detail), "Sprite   %d x %d",
                                         selectedSprite.vertices[1].vx*2, selectedSprite.vertices[2].vy*2);
    else if (object) snprintf(s->detail, sizeof(s->detail), "%d vertices   %d faces", s->vertices, s->faces);
    if (picked && logEvents) {
        fprintf(stderr, "track-selection %s  %s  %s  %s\n", s->name, s->motion, s->trigger, s->material);
    }
    if (f->focus && !s->hit.sky) {
        if (s->hit.sprite) {
            double centre[] = {s->centre[0], s->centre[1], s->centre[2]};
            FrameSprite(f, centre, s->radius);
        } else if (object) {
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
        if (m->object && (m->kind <= MOVE_BLINK || (m->kind == MOVE_NATIVE && m->effect.ticks > 0))) {
            int event = m->kind == MOVE_KEYS && (m->trigger >= 0 || (m->c & KEY_RADIUS));
            int order = event ? m->c >> KEY_LAP_SHIFT : 256;
            int at = f->clipCount++;
            while (at && order < f->clips[at-1].order) {
                f->clips[at] = f->clips[at-1];
                --at;
            }
            FlightClip *item = &f->clips[at];
            if (logEvents) fprintf(stderr, "track-clip %.16s %s\n", m->object->name,
                                   m->effect.label ? m->effect.label : "motion");
            item->order = order;
            item->model = m->object->name;
            snprintf(item->name, sizeof(item->name), "%.16s", item->model);
            CleanModelName(item->name);
            /* Identical instance names are common on retail circuits. */
            for (int j = 0; f->map && j < moverCount; j++) {
                if (j == i || !movers[j].object || strncmp(movers[j].object->name, item->model, 16)) continue;
                double nearest = HUGE_VAL;
                int section = 0;
                for (int k = 0; k < f->count; k++) {
                    double dx = f->map[k].x - m->object->skeleton->relative.t[0];
                    double dz = f->map[k].z - m->object->skeleton->relative.t[2];
                    if (dx*dx + dz*dz < nearest) {
                        nearest = dx*dx + dz*dz;
                        section = f->map[k].section;
                    }
                }
                size_t len = strlen(item->name);
                snprintf(item->name + len, sizeof(item->name) - len, "  ·  %03d", section);
                break;
            }
            if (m->kind == MOVE_NATIVE)
                snprintf(item->label, sizeof(item->label), "%s", m->effect.label);
            else if (event && order)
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

static Primitive *previewPrimitives;

/* The timeline counts 30 Hz frames. Retail PAL effects update at 25 Hz. */
static double EffectRate(void)
{
    return portPal && PortOriginalTrack() < 0 ? 25.0 / 30.0 : 1.0;
}

static double ClipEnd(const FlightStudio *s)
{
    if (clip && clip->kind == MOVE_SPIN) return fabs(clip->spinPeriod);
    if (clip && clip->kind == MOVE_NATIVE) return clip->effect.ticks / EffectRate();
    return s->length;
}

static FlightPose PreviewPose(double t)
{
    FlightPose pose = { .visible = 1 };
    int i;
    for (i = 0; i < 3; i++) pose.position[i] = preview.skeleton->relative.t[i];
    if (!clip) return pose;
    if (clip->effect.pose) clip->effect.pose(clip->object, (int)(t * EffectRate()), &pose);
    if (clip->kind == MOVE_KEYS) {
        pose = SampleKeys(clip, t);
        for (i = 0; i < 3; i++) pose.rotation[i] *= 360.0 / 4096;
        if (t < Key(clip, 0).frame) pose.visible = 0;
        if (t >= Key(clip, clip->keyCount-1).frame) pose.visible = Key(clip, clip->keyCount-1).seen;
    } else if (clip->kind == MOVE_SPIN && (unsigned)clip->a < 3 && clip->spinPeriod) {
        pose.rotation[clip->a] = 360 * (fmin(t, fabs(clip->spinPeriod)) / clip->spinPeriod + clip->c / 4096.);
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
        if (m->kind == MOVE_FLIPBOOK) Flipbook(m, frame);
    }
}

static void CloseStudio(FlightStudio *s)
{
    if (clip && clip->effect.paint) clip->effect.paint(NULL, -1);
    free(previewPrimitives);
    previewPrimitives = NULL;
    if (s->model) StudioPalettes(sceneTick);
    free(s->keys);
    *s = (FlightStudio){0};
    clip = NULL;
}

/* Material clips often live on a single sheet. Use the winding of the
   first textured face in world space so signs start upright and readable
   regardless of which way the artist placed them along the circuit. */
static void FaceMaterial(FlightStudio *s)
{
    const FT4 *face = (const FT4 *)preview.primitives;
    if (!preview.primitiveCount || (face->type != TypeFT4 && face->type != TypeGT4)) return;
    double edge[2][3], normal[3], world[3] = {0};
    for (int i = 0; i < 3; i++) if ((unsigned)face->coords[i] >= preview.vertexCount) return;
    SVECTOR a = preview.vertices[face->coords[0]];
    for (int i = 0; i < 2; i++) {
        SVECTOR b = preview.vertices[face->coords[i+1]];
        edge[i][0] = b.vx - a.vx;
        edge[i][1] = b.vy - a.vy;
        edge[i][2] = b.vz - a.vz;
    }
    for (int i = 0; i < 3; i++) {
        int j = (i+1)%3, k = (i+2)%3;
        normal[i] = edge[0][j]*edge[1][k] - edge[0][k]*edge[1][j];
    }
    for (int i = 0; i < 3; i++)
        for (int j = 0; j < 3; j++)
            world[i] += preview.skeleton->relative.m[i][j] * normal[j];
    double horizontal = hypot(world[0], world[2]);
    if (horizontal > 0) {
        s->faceOn = 1;
        s->frontYaw = atan2(world[0], world[2]);
        s->frontPitch = atan2(world[1], horizontal);
    }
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
    object = FlightObject(name);
    if (!object) return;
    preview = *object;
    s->model = s->request = name;
    s->sky = object == sceneSky;
    if (object == &selectedSprite.model)
        snprintf(s->motion, sizeof(s->motion), "%s", portFlight.selected.detail);
    s->speed = s->zoom = 1;
    s->loop = 1;
    for (i = 0; i < moverCount; i++) {
        if (movers[i].object == object) clip = &movers[i];
    }
    if (clip) {
        preview.primitiveCount = clip->primitives;
        FlightMotion(&info, object);
        snprintf(s->trigger, sizeof(s->trigger), "%s", info.trigger);
        if (clip->kind == MOVE_NATIVE) {
            FlightEffect *effect = &clip->effect;
            s->length = (int)ceil(ClipEnd(s));
            snprintf(s->motion, sizeof(s->motion), "%s", effect->label);
            if (effect->stride) {
                int count = (int)ceil(effect->ticks / effect->stride);
                s->keys = calloc(count, sizeof(int));
                if (s->keys) {
                    s->count = count;
                    for (i = 0; i < count; i++) s->keys[i] = (int)round(i * effect->stride / EffectRate());
                }
            }
            if (effect->paint) {
                s->material = 1;
                size_t bytes = 0;
                for (i = 0; i < preview.primitiveCount; i++) {
                    Primitive *prim = (Primitive *)((char *)object->primitives + bytes);
                    int size = PortPrimitiveSize(prim->type);
                    if (!size) break;
                    bytes += size;
                }
                if (i == preview.primitiveCount && bytes) previewPrimitives = malloc(bytes);
                if (previewPrimitives) preview.primitives = memcpy(previewPrimitives, object->primitives, bytes);
            }
        } else if (clip->kind == MOVE_KEYS) {
            s->length = Key(clip, clip->keyCount - 1).frame;
            s->keys = calloc(clip->keyCount, sizeof(int));
            if (s->keys) {
                s->count = clip->keyCount;
                for (i = 0; i < s->count; i++) s->keys[i] = Key(clip, i).frame;
            }
            snprintf(s->motion, sizeof(s->motion), "%d keys    %s", clip->keyCount, clip->a ? "Catmull-Rom" : "Linear");
        } else {
            s->length = clip->kind == MOVE_BLINK ? clip->a + clip->b : (int)fmin(2147483647., ceil(fabs(clip->spinPeriod)));
            snprintf(s->motion, sizeof(s->motion), "%s", info.motion);
        }
    }
    if (!clip && portFlight.selected.hit.model == name) {
        FlightSelection *selection = &portFlight.selected;
        for (i = 0; i < moverCount; i++) {
            const Mover *m = &movers[i];
            if ((m->kind != MOVE_CYCLE && m->kind != MOVE_FLASH && m->kind != MOVE_FLIPBOOK) ||
                selection->hit.palette != m->a) continue;
            s->material = 1;
            int steps = m->kind == MOVE_CYCLE ? (m->c >> 8) - (m->c & 255) + 1 : m->keyCount;
            s->length = (int)fmin(2147483647., (double)steps * m->b);
            const char *label = m->kind == MOVE_FLIPBOOK ? "Flipbook" : m->kind == MOVE_FLASH ? "Light sequence" : "Palette cycle";
            snprintf(s->motion, sizeof(s->motion), "%s    %d steps", label, steps);
            if (m->kind == MOVE_FLIPBOOK) {
                s->keys = calloc(steps, sizeof(int));
                if (s->keys) {
                    s->count = steps;
                    for (int j = 0; j < steps; j++) s->keys[j] = j * m->b;
                }
                break;
            }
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
    /* Show flat rotors and vertically hovering droids from the front. */
    s->faceOn = object == &selectedSprite.model || (clip && (clip->effect.faceOn ||
                (clip->kind == MOVE_SPIN && clip->a == 2 && !PortOriginalTrackIsNew())));
    if (clip && clip->kind == MOVE_NATIVE && !s->sky && !clip->effect.pose && !s->faceOn) FaceMaterial(s);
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
    if (s->sky) s->radius = 0; /* Always look out from the panorama. */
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
    s->panScale = (float)((s->sky ? s->meshRadius / s->zoom : distance) / 160.);
    StudioPalettes((int)s->frame);
    s->pose = PreviewPose(s->frame);
    if (previewPrimitives) clip->effect.paint(&preview, (int)(s->frame * EffectRate()));
    if (!s->sky && clip && (clip->kind == MOVE_KEYS || clip->kind == MOVE_SPIN || clip->effect.pose)) {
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
        /* XL applies the sky's bob in camera space, after the rotation. */
        view.t[1] += s->pose.position[1] - preview.skeleton->relative.t[1];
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
        PortTwoSided(s->faceOn || (clip && clip->effect.paint && !s->sky));
        PortExactDepth(1);
        if (s->sky) PortDrawSkyFar(&preview, &view);
        else PortDrawObjectFar(&preview, &view, NULL);
        PortExactDepth(0);
        PortTwoSided(0);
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

/* Follow the actual section links. Forks can have two incoming references,
   and the merge also points back to the branch. Keep pit detours out of a lap. */
static int RacingFork(TrackData *road, TrackSection *way)
{
    if (!way || way == (TrackSection *)-1 || !(way->flags & TRACK_JUNCTION_START)) return 0;
    for (int i=0; i<road->sectionCount; i++, way=way->nextSection.ptr) {
        for (int j=0; j<way->faceCount; j++)
            if (road->faces[(u_short)way->faceStart+j].flags & PIT_LANE) return 0;
        if (way->flags & TRACK_JUNCTION_END) return 1;
    }
    return 0;
}

static void BuildRun(PortFlight *f, TrackData *road)
{
    FlightRun *r = &f->run;
    if (!r->points) return;
    TrackSection *start = road->sections;
    for (int i=0; i<road->sectionCount; i++)
        if (road->sections[i].secNo == f->startLine) start = &road->sections[i];
    TrackSection *s = start;
    r->length = 0;
    r->count = 0;
    r->hasFork = 0;
    r->alternate = r->requested;
    for (int i=0; i<road->sectionCount; i++) {
        TrackSection *next = s->nextSection.ptr;
        if (RacingFork(road, s->junction.ptr)) {
            r->hasFork = 1;
            if (r->alternate) next = s->junction.ptr;
        }
        double length = hypot(hypot(next->centre.vx-s->centre.vx, next->centre.vz-s->centre.vz),
                              next->centre.vy-s->centre.vy);
        if (length > 0) {
            FlightPoint *p = &r->points[r->count++];
            *p = (FlightPoint){{s->centre.vx,s->centre.vy,s->centre.vz},r->length,s->secNo};
            r->length += length;
        }
        s = next;
        if (s == start) break;
    }
    if (s != start || r->count < 3) r->count = r->active = 0;
}

/* A distance-based Hermite curve keeps the pace through uneven section
   lengths. Both sides of the finish line use the same tangent. */
static void RunPoint(const FlightRun *r, double distance, double out[3])
{
    int n = r->count, i = 0, hi = n;
    distance = fmod(distance, r->length);
    while (hi-i > 1) {
        int mid = (hi+i)/2;
        if (r->points[mid].at <= distance) i = mid;
        else hi = mid;
    }
    const FlightPoint *a = r->points+(i+n-1)%n, *b = r->points+i;
    const FlightPoint *c = r->points+(i+1)%n, *d = r->points+(i+2)%n;
    double span = c->at-b->at + (i+1 == n ? r->length : 0);
    double u = (distance-b->at)/span, v = 1-u;
    double before = b->at-a->at + (!i ? r->length : 0);
    double after = d->at-c->at + (i+2 == n ? r->length : 0);
    for (int k=0; k<3; k++) {
        double m = (c->xyz[k]-a->xyz[k])*span/(span+before);
        double t = (d->xyz[k]-b->xyz[k])*span/(span+after);
        out[k] = b->xyz[k] + u*u*(3-2*u)*(c->xyz[k]-b->xyz[k]) + u*v*(v*m-u*t);
    }
}

static void RunCamera(PortFlight *f, TrackData *road, float dt)
{
    FlightRun *r = &f->run;
    if (r->requested != r->alternate) {
        /* Preserve progress if the camera is already inside a fork.
           Alternate sections need not share main-route section numbers. */
        double fraction = r->distance / r->length;
        BuildRun(f, road);
        r->distance = fraction * r->length;
    }
    if (!r->active || !r->count) return;
    if (r->restart) {
        r->restart = 0;
        f->seek = f->startLine;
        r->lap = 1;
    }
    if (f->seek >= 0) {
        double best = HUGE_VAL;
        for (int i=0; i<r->count; i++) {
            FlightPoint *p = r->points+i;
            double diff = abs(p->section-f->seek);
            if (diff < best) { best = diff; r->distance = p->at; }
        }
        f->seek = FLIGHT_FREE;
        r->yaw = r->pitch = 0;
        f->zoom = 1;
    } else if (!f->frozen && !r->scrubbing) {
        r->distance += 20000 * dt * r->speed;
        if (r->distance >= r->length) {
            r->distance = fmod(r->distance, r->length);
            r->lap++;
        }
    }
    double here[3], ahead[3];
    RunPoint(r, r->distance, here);
    RunPoint(r, r->distance+3800, ahead);
    double dx = ahead[0]-here[0], dz = ahead[2]-here[2];
    f->x = here[0];
    f->y = here[1]-900;
    f->z = here[2];
    r->yaw += f->mouseX*.003f + (f->panRight-f->panLeft)*dt*1.75f;
    r->pitch += f->mouseY*.003f + (f->panDown-f->panUp)*dt*1.5f;
    r->pitch = fmax(-1.5, fmin(1.5, r->pitch));
    f->yaw = atan2(dx,dz) + r->yaw;
    f->pitch = atan2(ahead[1]-here[1]+320, hypot(dx,dz)) + r->pitch;
    if (logEvents) fprintf(stderr,"track-run %d %d %.1f %.1f\n",r->lap,r->alternate,r->distance,r->length);
}

static void FlightMetadata(PortFlight *f, TrackData *road)
{
    int guest = PortOriginalTrack();
    f->source = PortOriginalTrackIsNew() ? "Concept" : guest >= 0 ? PortOriginalTrackGame(guest) : "Wipeout XL";
    f->description = PortNewTrackText();
    f->modelId = PortOriginalTrackModel(guest);
    f->vertices = road->vertexCount;
    f->faces = road->faceCount;
    f->objects = f->sprites = f->speedPads = f->weaponPads = f->pits = 0;
    f->low = f->high = -road->sections[0].centre.vy;
    for (int i=0; i<road->sectionCount; i++) {
        float y = -road->sections[i].centre.vy;
        f->low = fminf(f->low, y);
        f->high = fmaxf(f->high, y);
    }
    f->run = (FlightRun){.points=calloc(road->sectionCount,sizeof(FlightPoint)), .speed=1};
    BuildRun(f, road);
    f->length = f->run.length;
    for (int i=0; i<road->faceCount; i++) {
        int flags = road->faces[i].flags;
        if (!(flags & TRACK_BASE)) continue;
        if (flags & SPEED_UP) f->speedPads++;
        if (flags & (WEAPON_GRID_LEFT | WEAPON_GRID_RIGHT)) f->weaponPads++;
        if (flags & PIT_LANE) f->pits++;
    }
    for (int i=0; i<sceneCount; i++) {
        for (Object *o=scene[i]; o; o=o->next) {
            if (o == sceneSky) continue;
            f->objects++;
            Poly p = {.prim=o->primitives};
            for (int j=0; j<o->primitiveCount; j++) {
                int size = PortPrimitiveSize(p.prim->type);
                if (!size) break;
                if (p.prim->type == TypeTSPR || p.prim->type == TypeBSPR) f->sprites++;
                p.ptr = (char *)p.ptr + size;
            }
        }
    }
}

static void ShowInTrack(PortFlight *f)
{
    FlightStudio *s = &f->studio;
    Object *object = FlightObject(s->model);
    if (!object) return;
    int same = f->selected.hit.model == s->model;
    FlightHit hit = same ? f->selected.hit : (FlightHit){.model=s->model, .sky=s->sky, .palette=-1, .depth=1};
    RestoreEvent();
    f->selected = (FlightSelection){.hit = hit};
    f->seek = FLIGHT_FREE;
    f->zoom = 1;
    if (s->sky) {
        f->hideSky = 0;
        f->yaw = s->yaw;
        f->pitch = s->pitch;
        return;
    }
    f->hideScene = 0;
    if (!object->primitiveCount && clip && clip->kind == MOVE_KEYS &&
        (clip->trigger >= 0 || (clip->c & KEY_RADIUS))) {
        double t = s->frame;
        if (!PreviewPose(t).visible) {
            for (int i = 0; i < clip->keyCount; i++) {
                MotionKey key = Key(clip, i);
                if (key.seen) { t = key.frame; break; }
            }
        }
        stagedEvent = object;
        parkedSkeleton = object->skeleton;
        eventPose = *parkedSkeleton;
        object->skeleton = &eventPose;
        FlightPose pose = SampleKeys(clip, t);
        pose.visible = 1;
        ApplyPose(clip, pose);
    }

    /* Frame the mesh, not its animation's culling volume. The pivot can
       be outside the model, and trains have a separate draw-time pose. */
    FlightSelection *selection = &f->selected;
    for (int i = 0; i < 3; i++) selection->centre[i] = object->skeleton->relative.t[i];
    FlightMotion(selection, object);
    double centre[3];
    for (int i = 0; i < 3; i++) {
        centre[i] = selection->centre[i];
        for (int j = 0; j < 3; j++)
            centre[i] += object->skeleton->relative.m[i][j] * s->meshCentre[j] / 4096.;
    }
    if (hit.sprite) {
        FrameSprite(f, centre, s->meshRadius);
    } else {
        if (same && !stagedEvent) {
            /* Approach from the side the user could already see. */
            double dx = centre[0] - f->x, dy = centre[1] - f->y, dz = centre[2] - f->z;
            f->yaw = atan2(dx, dz);
            f->pitch = atan2(dy, hypot(dx, dz));
        } else {
            f->yaw = s->yaw;
            /* Give dormant flyovers a view down over the surrounding road. */
            f->pitch = stagedEvent ? fmax(.65, s->pitch) : s->pitch;
        }
        double distance = fmax(650, s->meshRadius * 3.2);
        double right = f->inspector ? distance * .24 : 0;
        f->x = centre[0] - distance * cos(f->pitch) * sin(f->yaw) + right * cos(f->yaw);
        f->y = centre[1] - distance * sin(f->pitch);
        f->z = centre[2] - distance * cos(f->pitch) * cos(f->yaw) - right * sin(f->yaw);
    }
    if (logEvents) fprintf(stderr, "track-show %.16s %.0f %.0f %.0f\n", s->model, centre[0], centre[1], centre[2]);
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
            if (logEvents) fprintf(stderr, "track-viewer close\n");
            *camera = saved;
            *camera->camPos = position;
            *camera->camPos->super = rotation;
            camera->camPos->update = camera->camPos->super->update = 1;
            RestoreEvent();
            CloseStudio(&f->studio);
            f->clipCount = 0;
            free(f->run.points);
            f->run = (FlightRun){0};
            free(f->map);
            f->map = NULL;
            f->frozen = f->pixels = 0;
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
        f->count = road->sectionCount;
        FlightMap(f, road);
        FlightMetadata(f, road);
        FlightLibrary(f);
        f->speed = f->zoom = 1;
        if (logEvents) fprintf(stderr, "track-viewer open %s %s\n",
                               f->paused ? "paused" : f->results ? "results" : "race", f->name);
        f->seek = f->opening ? FLIGHT_OPENING : FLIGHT_HOME;
        f->opening = 0;
    }
    FlightStudio *studio = &f->studio;
    if (studio->request != studio->model) {
        if (studio->showInTrack) { f->run.active = 0; ShowInTrack(f); }
        OpenStudio(studio);
        f->pick = f->picking = f->outlined = 0;
    } else if (studio->model && studio->playing && studio->length > 0) {
        studio->frame += studio->speed * 30.0 / (portPal ? 25 : 30);
        double end = ClipEnd(studio);
        if (studio->frame > end) {
            studio->frame = studio->loop ? fmod(studio->frame, end) : studio->length;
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
    if (f->focus || f->forward || f->back || f->left || f->right || f->rise || f->fall ||
        f->seek == FLIGHT_OPENING || f->seek == FLIGHT_HOME) f->run.active = 0;
    FlightInspect(f, road);
    if (f->run.active) RunCamera(f, road, dt);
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
        /* Retail tunnels and start gantries can be lower than the
           overhead view used on the Concept circuits. */
        int overhead = f->seek == FLIGHT_HOME && PortOriginalTrackIsNew();
        f->y = s->centre.vy - (overhead ? 2950 : 1300);
        f->z = s->centre.vz;
        f->yaw = atan2f(ahead->centre.vx - f->x, ahead->centre.vz - f->z);
        f->pitch = overhead ? .18f : .08f;
        f->seek = FLIGHT_FREE;
    }
    if (!f->run.active) {
        f->yaw += f->mouseX * .003f + (f->panRight - f->panLeft) * dt * 1.75f;
        f->pitch += f->mouseY * .003f + (f->panDown - f->panUp) * dt * 1.5f;
    }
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
