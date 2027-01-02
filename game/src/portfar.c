/* Port: the whole track in view (see portfar.h). */
#include <math.h>
#include <stdlib.h>

#include "functions.h"
#include "portfar.h"
#include "../../platform/flight.h"
#include "trails.h"
#include "effects.h"
#include "port_platform.h"
#include "../../platform/psx/gte.h"
#include "../../platform/n64look.h"

extern TrackData *track;
extern Object   **trackObjects;
extern short      CurrentScreen;
extern int        ownShip;
extern int        remoteShip;
extern int        ghostShip;
extern int        raceType;
extern ShipData  *shipIndex;
extern Shadow    *shadowData;

/* The game's ordering table has 0x2000 entries; the sky is linked into the last. Primitives the game
   would put at or beyond FAR_ENTRY go into the far table, linked in at FAR_ENTRY: drawn after the sky,
   before everything the game linked nearer. */
#define OT_ENTRIES   0x2000
#define FAR_ENTRY    (OT_ENTRIES - 2)
#define FAR_BUCKETS  16384
#define FAR_START    ((double)FAR_ENTRY * 4) /* the depth of FAR_ENTRY for the track's slots */
#define FAR_STEP     32.0                    /* depth units per far bucket */
#define ARENA_BYTES  (6 << 20)               /* primitives per screen */
#define MARK_SLOTS   1024                    /* objects marked per frame */
#define NEAR_BYTES   (256 << 10)             /* PortNearAlloc's, per screen */

static u_long   farTable[2][FAR_BUCKETS];
static char     arena[2][ARENA_BYTES];
static int      arenaUsed[2];
static uint32_t arenaFrame[2];
static char     nearArena[2][NEAR_BYTES];
static int      nearUsed[2];
static uint32_t nearFrame[2];
static uint32_t frame = 1;
static uint32_t *faceMarks;      /* the frame each track face was last drawn by the game */
static int      faceMarkCount;
static uint32_t shipMarks[15];
static int      farShips;        /* the ships the far view drew this frame, until their engine flares are drawn */
static int      shadowShips;     /* the ships DrawShadow gave a shadow this frame */
static uint32_t shadowFrame;     /* ... the frame that was */
static u_long  *flareSlot;       /* where DrawFlare links the flare it draws for the far view (PortFlareSlot) */
/* The objects the game drew this frame, and which of their primitives it handled (drew, or culled as
   facing away): the GTE rejects every polygon with a vertex deeper than 32767 (IR3 saturates) while the
   game draws objects to 38200, so objects in between are "drawn" with nothing on screen. */
static struct {
    Object        *object;
    uint32_t       frame;
    unsigned char *drawn;
    int            count, capacity;
} objectMarks[MARK_SLOTS];
static int enabled = -1;
static double farStep = FAR_STEP;

/* Live: the debug console turns it on and off. */
static int Enabled(void)
{
    int on = PortFarViewEnabled();

    if (on && enabled < 0) {
        enabled = 1;
        PsxLinkRegion(arena, sizeof(arena));
        PsxLinkRegion(farTable, sizeof(farTable));
        PsxLinkRegion(nearArena, sizeof(nearArena));
    }
    return on;
}

void PortFarMarkFace(Face *face)
{
    int index;

    if (!track || !Enabled()) {
        return;
    }
    if (faceMarkCount < track->faceCount) {
        faceMarks = realloc(faceMarks, (size_t)track->faceCount * sizeof(*faceMarks));
        memset(faceMarks + faceMarkCount, 0, (size_t)(track->faceCount - faceMarkCount) * sizeof(*faceMarks));
        faceMarkCount = track->faceCount;
    }
    index = (int)(face - track->faces);
    if (index >= 0 && index < faceMarkCount) {
        faceMarks[index] = frame;
    }
}

int PortFarFaceDrawn(Face *face)
{
    int index = track ? (int)(face - track->faces) : -1;

    return index >= 0 && index < faceMarkCount && faceMarks[index] == frame;
}

static int ObjectSlot(Object *object)
{
    uintptr_t key = (uintptr_t)object;

    return (int)((key >> 4) ^ (key >> 13)) & (MARK_SLOTS - 1);
}

/* The mark slot of an object this frame (created when `create`), or -1. */
static int MarkSlot(Object *object, int create)
{
    int slot = ObjectSlot(object), probe;

    for (probe = 0; probe < MARK_SLOTS; probe++, slot = (slot + 1) & (MARK_SLOTS - 1)) {
        if (objectMarks[slot].frame != frame) {
            if (!create) {
                return -1;
            }
            objectMarks[slot].object = object;
            objectMarks[slot].frame = frame;
            objectMarks[slot].count = 0;
            return slot;
        }
        if (objectMarks[slot].object == object) {
            return slot;
        }
    }
    return -1;
}

unsigned char *PortFarObjectPrimitives(Object *object)
{
    int slot, count = (u_short)object->primitiveCount;

    if (!Enabled() || (slot = MarkSlot(object, 1)) < 0) {
        return NULL;
    }
    if (objectMarks[slot].capacity < count) {
        objectMarks[slot].drawn = realloc(objectMarks[slot].drawn, (size_t)count);
        objectMarks[slot].capacity = count;
    }
    memset(objectMarks[slot].drawn, 0, (size_t)count);
    objectMarks[slot].count = count;
    return objectMarks[slot].drawn;
}

const unsigned char *PortFarObjectDrawn(Object *object, int *complete)
{
    int slot = MarkSlot(object, 0), i;

    *complete = 0;
    if (slot < 0) {
        return NULL;
    }
    *complete = 1;
    for (i = 0; i < objectMarks[slot].count; i++) {
        if (!objectMarks[slot].drawn[i]) {
            *complete = 0;
            break;
        }
    }
    return objectMarks[slot].drawn;
}

void PortFarMarkShip(int ship)
{
    if (ship >= 0 && ship < 15) {
        shipMarks[ship] = frame;
    }
}

/* ---- scenery polygons laid over one another ----

   Some tracks have a polygon twice, on the same corners, in two colours or with other texels: a hillside triangle
   of Terramax that two neighbouring pieces of terrain share, a whole hillside of Karbonis V. Both go into the same
   slot of the ordering table, where the order the objects were drawn in decides which shows, and that order changes
   from one section's list to the next and between the game's pass and this one. The polygon blinked. Of such a
   group only one is drawn in a frame: the one that looks most like the scenery around it (ChooseTwins). Where
   that does not tell them apart it is the one the console shows on top: DrawLandscape draws the last object of
   the list first, and the packet linked first into a slot is drawn last. */
#define TWIN_SLACK 4.0 /* world units two copies of a corner may differ by (GteJoinSceneryCorner's) */

typedef struct ScenePolygon {
    Object *object;
    int     index, count, flag;
    double  at[4][3], centre[3], normal[3];
    int     textured, page, clut;
    u_char  uv[8];
    u_char  colour[4][3];
    int     looked;
    double  look[3];
} ScenePolygon;

typedef struct Twin {
    Object  *object;
    MATRIX   placed; /* where its object stood when the scene was loaded */
    int      group;
    u_long  *packet; /* this frame's */
} Twin;

typedef struct TwinGroup {
    int      first, count;
    uint32_t frame;
    int      shown; /* the twin that shows in `frame` */
} TwinGroup;

static Twin      *twins;
static TwinGroup *twinGroups;
static int        twinCount, twinGroupCount;
static struct {
    Object *object;
    int    *of; /* each primitive's twin + 1, or 0 */
    int     count;
} *twinned;
static int twinnedCount, twinsOn;

static int ScenePolygonBytes(int type)
{
    static const unsigned char bytes[] = {0, sizeof(F3), sizeof(FT3), sizeof(F4), sizeof(FT4), sizeof(G3),
                                          sizeof(GT3), sizeof(G4), sizeof(GT4), 0, sizeof(SPR), sizeof(SPR)};

    return type > 0 && type < (int)sizeof(bytes) ? bytes[type] : 0;
}

/* Reads a polygon of the scene in world space; 0 for what is none, or may not be left out. */
static int ReadScenePolygon(Object *object, Poly prim, ScenePolygon *out)
{
    const MATRIX  *m = &object->skeleton->relative;
    const short   *coords;
    const CVECTOR *colour;
    int            type = prim.prim->type, i, k;
    double         e[2][3], length;

    if (type < TypeF3 || type > TypeGT4 || (prim.f3->flag & (Translucent | N64_PRIM_MATERIAL))) {
        return 0;
    }
    out->object = object;
    out->flag = prim.f3->flag;
    out->count = type == TypeF4 || type == TypeFT4 || type == TypeG4 || type == TypeGT4 ? 4 : 3;
    out->textured = !(type & 1);
    coords = out->count == 4 ? prim.f4->coords : prim.f3->coords;
    if (out->textured) {
        out->page = (u_short)(out->count == 4 ? prim.ft4->tsb : prim.ft3->tsb);
        out->clut = (u_short)(out->count == 4 ? prim.ft4->cba : prim.ft3->cba);
        memcpy(out->uv, out->count == 4 ? &prim.ft4->u0 : &prim.ft3->u0, (size_t)out->count * 2);
    }
    switch (type) {
    case TypeF3: colour = &prim.f3->colour; break;
    case TypeFT3: colour = &prim.ft3->colour; break;
    case TypeF4: colour = &prim.f4->colour; break;
    case TypeFT4: colour = &prim.ft4->colour; break;
    case TypeG3: colour = prim.g3->colour; break;
    case TypeGT3: colour = prim.gt3->colour; break;
    case TypeG4: colour = prim.g4->colour; break;
    default: colour = prim.gt4->colour; break;
    }
    out->centre[0] = out->centre[1] = out->centre[2] = 0;
    for (i = 0; i < out->count; i++) {
        /* (the scenery's renderer draws textured ones flat, in their first colour: objdraw.c) */
        int each = type >= TypeG3 && (!out->textured || (out->flag & N64_PRIM));
        const CVECTOR *lit = &colour[each ? i : 0];
        const SVECTOR *v;

        if ((u_short)coords[i] >= (u_short)object->vertexCount) {
            return 0;
        }
        v = object->vertices + coords[i];
        out->colour[i][0] = lit->r;
        out->colour[i][1] = lit->g;
        out->colour[i][2] = lit->b;
        for (k = 0; k < 3; k++) {
            out->at[i][k] = (m->m[k][0] * (double)v->vx + m->m[k][1] * (double)v->vy + m->m[k][2] * (double)v->vz) / 4096.0 +
                            m->t[k];
            out->centre[k] += out->at[i][k] / out->count;
        }
    }
    for (k = 0; k < 3; k++) {
        e[0][k] = out->at[1][k] - out->at[0][k];
        e[1][k] = out->at[2][k] - out->at[0][k];
    }
    for (k = 0; k < 3; k++) {
        out->normal[k] = e[0][(k + 1) % 3] * e[1][(k + 2) % 3] - e[0][(k + 2) % 3] * e[1][(k + 1) % 3];
    }
    length = sqrt(out->normal[0] * out->normal[0] + out->normal[1] * out->normal[1] + out->normal[2] * out->normal[2]);
    return length > 16 * TWIN_SLACK * TWIN_SLACK; /* (not a speck, whose corners cannot be told apart) */
}

static int Near(const double a[3], const double b[3])
{
    return fabs(a[0] - b[0]) <= TWIN_SLACK && fabs(a[1] - b[1]) <= TWIN_SLACK && fabs(a[2] - b[2]) <= TWIN_SLACK;
}

static int Solid(const ScenePolygon *p)
{
    int u0 = 255, v0 = 255, u1 = 0, v1 = 0, i;

    if (!p->textured) {
        return 1;
    }
    for (i = 0; i < p->count; i++) {
        u0 = p->uv[2 * i] < u0 ? p->uv[2 * i] : u0;
        u1 = p->uv[2 * i] > u1 ? p->uv[2 * i] : u1;
        v0 = p->uv[2 * i + 1] < v0 ? p->uv[2 * i + 1] : v0;
        v1 = p->uv[2 * i + 1] > v1 ? p->uv[2 * i + 1] : v1;
    }
    return PortTextureSolid(p->page, p->clut, u0, v0, u1, v1);
}

/* Whether `over` hides all of `under` wherever `under` would show. */
static int Covers(const ScenePolygon *over, const ScenePolygon *under)
{
    int    same[4], used = 0, texels, i, j;
    double facing = over->normal[0] * under->normal[0] + over->normal[1] * under->normal[1] +
                    over->normal[2] * under->normal[2];

    if (over->count != under->count || !Near(over->centre, under->centre)) {
        return 0;
    }
    if ((over->flag & SingleSided) && (facing <= 0 || !(under->flag & SingleSided))) {
        return 0; /* the two sides of a sign, or `under` alone shows from behind */
    }
    texels = over->textured && under->textured && over->page == under->page && over->clut == under->clut;
    for (i = 0; i < over->count; i++) {
        for (j = 0; j < under->count && ((used >> j & 1) || !Near(over->at[i], under->at[j])); j++) {
        }
        if (j == under->count) {
            return 0;
        }
        used |= 1 << j;
        same[i] = j;
        texels = texels && over->uv[2 * i] == under->uv[2 * j] && over->uv[2 * i + 1] == under->uv[2 * j + 1];
    }
    if (over->count == 4 && (same[1] == 0 || same[1] == 3)) {
        return 0; /* folded along the other diagonal */
    }
    /* Through cut-out texels of its own the other would have shown. */
    return texels || Solid(over);
}

static int ByCentre(const void *a, const void *b)
{
    double d = (*(ScenePolygon *const *)a)->centre[0] - (*(ScenePolygon *const *)b)->centre[0];

    return d < 0 ? -1 : d > 0;
}

/* The colour a polygon shows on average: its texels, lit as the scenery's renderer lights them. */
static const double *Look(ScenePolygon *p)
{
    static const int halves[2][3] = {{0, 1, 2}, {1, 3, 2}};
    double           seen = 0;
    int              h, a, b, k;

    if (p->looked) {
        return p->look;
    }
    p->looked = 1;
    for (h = 0; h < p->count - 2; h++) {
        const int *c = halves[h];

        for (a = 0; a < 8; a++) {
            for (b = 0; a + b < 8; b++) {
                double w[3] = {(a + 1 / 3.0) / 8, (b + 1 / 3.0) / 8, (7 - a - b + 1 / 3.0) / 8};
                double texel[3] = {128, 128, 128};

                if (p->textured) {
                    double u = 0, v = 0;
                    int    t;

                    for (k = 0; k < 3; k++) {
                        u += w[k] * p->uv[2 * c[k]];
                        v += w[k] * p->uv[2 * c[k] + 1];
                    }
                    t = PortTextureTexel(p->page, p->clut, (int)(u + 0.5), (int)(v + 0.5));
                    if (!t) {
                        continue;
                    }
                    for (k = 0; k < 3; k++) {
                        texel[k] = (t >> (5 * k) & 31) * 8;
                    }
                }
                for (k = 0; k < 3; k++) {
                    double lit = (w[0] * p->colour[c[0]][k] + w[1] * p->colour[c[1]][k] + w[2] * p->colour[c[2]][k]) *
                                 texel[k] / 128;

                    p->look[k] += lit < 255 ? lit : 255;
                }
                seen++;
            }
        }
    }
    for (k = 0; k < 3 && seen > 0; k++) {
        p->look[k] /= seen;
    }
    return p->look;
}

static double Unlike(ScenePolygon *a, ScenePolygon *b)
{
    const double *x = Look(a), *y = Look(b);

    return fabs(x[0] - y[0]) + fabs(x[1] - y[1]) + fabs(x[2] - y[2]);
}

static double Dot(const double a[3], const double b[3])
{
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

/* How much `q` carries on the surface of `p`: the length of the edge they share, less the more it bends there. */
static double CarriesOn(const ScenePolygon *p, const ScenePolygon *q)
{
    static const int sides[2][4][2] = {{{0, 1}, {1, 2}, {2, 0}}, {{0, 1}, {0, 2}, {1, 3}, {2, 3}}};
    double           facing = Dot(p->normal, q->normal) / sqrt(Dot(p->normal, p->normal) * Dot(q->normal, q->normal));
    int              shared = 0, i, j;

    if (!(p->flag & q->flag & SingleSided)) {
        facing = fabs(facing);
    }
    if (facing <= 0) {
        return 0;
    }
    for (i = 0; i < p->count; i++) {
        for (j = 0; j < q->count; j++) {
            if (Near(p->at[i], q->at[j])) {
                shared |= 1 << i;
                break;
            }
        }
    }
    if (!(shared & (shared - 1))) {
        return 0;
    }
    for (i = 0; i < p->count; i++) {
        const int *side = sides[p->count - 3][i];

        if ((shared >> side[0] & 1) && (shared >> side[1] & 1)) {
            double e[3];

            for (j = 0; j < 3; j++) {
                e[j] = p->at[side[0]][j] - p->at[side[1]][j];
            }
            facing *= facing;
            return sqrt(Dot(e, e)) * facing * facing;
        }
    }
    return 0;
}

static int PatchOf(int *patch, int g)
{
    while (patch[g] != g) {
        g = patch[g] = patch[patch[g]];
    }
    return g;
}

/* Puts first in each group the copy that looks most like the scenery around it. Copies side by side that come
   from the same two objects, a hillside laid twice, are chosen together, so that no seam runs through them.
   `of[group->first ...]` are the polygons of each group, in the console's order. */
static void ChooseTwins(ScenePolygon *all, int count, const int *groupOf, int *of)
{
    int    *patch = malloc((size_t)twinGroupCount * sizeof(int));
    double *unlike = calloc((size_t)twinCount, sizeof(double));
    double *reach = calloc((size_t)count, sizeof(double));
    int     g, i, r, k;

    if (!patch || !unlike || !reach) {
        goto done;
    }
    for (i = 0; i < count; i++) {
        for (k = 0; k < all[i].count; k++) {
            double e[3] = {all[i].at[k][0] - all[i].centre[0], all[i].at[k][1] - all[i].centre[1],
                           all[i].at[k][2] - all[i].centre[2]};
            double d = sqrt(Dot(e, e));

            reach[i] = d > reach[i] ? d : reach[i];
        }
    }
    for (g = 0; g < twinGroupCount; g++) {
        patch[g] = g;
    }
    for (g = 0; g < twinGroupCount; g++) {
        TwinGroup    *group = &twinGroups[g];
        ScenePolygon *p = &all[of[group->first]];

        for (i = 0; i < count; i++) {
            ScenePolygon *q = &all[i];
            double        e[3] = {q->centre[0] - p->centre[0], q->centre[1] - p->centre[1], q->centre[2] - p->centre[2]};
            double        far = reach[of[group->first]] + reach[i] + 2 * TWIN_SLACK, weight;

            if (groupOf[i] == g || Dot(e, e) > far * far || (weight = CarriesOn(p, q)) <= 0) {
                continue;
            }
            if (groupOf[i] >= 0) {
                TwinGroup *other = &twinGroups[groupOf[i]];

                for (r = 0; r < group->count && r < other->count &&
                            all[of[group->first + r]].object == all[of[other->first + r]].object; r++) {
                }
                if (r == group->count && r == other->count) {
                    patch[PatchOf(patch, groupOf[i])] = PatchOf(patch, g);
                }
                continue;
            }
            for (r = 0; r < group->count; r++) {
                unlike[group->first + r] += weight * Unlike(&all[of[group->first + r]], q);
            }
        }
    }
    for (g = 0; g < twinGroupCount; g++) {
        int whole = PatchOf(patch, g);

        for (r = 0; whole != g && r < twinGroups[g].count; r++) {
            unlike[twinGroups[whole].first + r] += unlike[twinGroups[g].first + r];
        }
    }
    for (g = 0; g < twinGroupCount; g++) {
        const double *sum = &unlike[twinGroups[g].first];
        int           best = 0;

        if (PatchOf(patch, g) != g) {
            continue;
        }
        for (r = 1; r < twinGroups[g].count; r++) {
            if (sum[r] >= sum[best] * 0.95) {
                continue; /* too little in it to leave the console's order */
            }
            for (i = 0; i < twinGroupCount; i++) {
                const int *copies = &of[twinGroups[i].first];

                if (PatchOf(patch, i) != g) {
                    continue;
                }
                for (k = 0; k < twinGroups[i].count && (k == r || Covers(&all[copies[r]], &all[copies[k]])); k++) {
                }
                if (k < twinGroups[i].count) {
                    break;
                }
            }
            best = i == twinGroupCount ? r : best;
        }
        twinGroups[g].shown = best;
    }
    for (g = 0; g < twinGroupCount; g++) {
        int *copies = &of[twinGroups[g].first], chosen;

        r = twinGroups[PatchOf(patch, g)].shown;
        chosen = copies[r];
        memmove(copies + 1, copies, (size_t)r * sizeof(int));
        copies[0] = chosen;
    }
    for (g = 0; g < twinGroupCount; g++) {
        twinGroups[g].shown = 0;
    }
done:
    free(patch);
    free(unlike);
    free(reach);
}

void PortTwinsFind(Object *objects)
{
    ScenePolygon *all, **swept;
    Object      **list, *object;
    int          *root, *members, *of = NULL;
    int           total = 0, listed = 0, count = 0, i, j, n, t;

    for (i = 0; i < twinnedCount; i++) {
        free(twinned[i].of);
    }
    free(twinned);
    free(twins);
    free(twinGroups);
    twinned = NULL;
    twins = NULL;
    twinGroups = NULL;
    twinnedCount = twinCount = twinGroupCount = 0;
    if (PortTracing() || PortOriginalTrackIsNew()) {
        return; /* (the port's own tracks have none, and much of their scenery moves) */
    }
    for (object = objects; object; object = object->next, listed++) {
        total += (u_short)object->primitiveCount;
    }
    list = malloc(((size_t)listed + 1) * sizeof(*list));
    all = calloc((size_t)total + 1, sizeof(*all));
    swept = malloc(((size_t)total + 1) * sizeof(*swept));
    root = malloc(((size_t)total + 1) * sizeof(*root));
    members = calloc((size_t)total + 1, sizeof(*members));
    if (!list || !all || !swept || !root || !members) {
        goto done;
    }
    for (object = objects, i = 0; object; object = object->next) {
        list[i++] = object;
    }
    while (listed-- > 0) { /* in the console's order, the topmost first */
        Poly prim;
        int  size;

        object = list[listed];
        prim.prim = object->primitives;
        for (i = 0; i < (u_short)object->primitiveCount && (size = ScenePolygonBytes(prim.prim->type)); i++) {
            if (ReadScenePolygon(object, prim, &all[count])) {
                all[count].index = i;
                root[count] = count;
                swept[count] = &all[count];
                count++;
            }
            prim.ptr += size;
        }
    }
    qsort(swept, (size_t)count, sizeof(*swept), ByCentre);
    for (i = 0; i < count; i++) {
        for (j = i + 1; j < count && swept[j]->centre[0] - swept[i]->centre[0] <= TWIN_SLACK; j++) {
            int a = (int)(swept[i] - all), b = (int)(swept[j] - all);
            int over = a < b ? a : b, under = a < b ? b : a;

            if (over < root[under] && Covers(&all[over], &all[under])) {
                root[under] = over;
            }
        }
    }
    for (i = 0; i < count; i++) {
        if (root[root[i]] != root[i]) {
            root[i] = Covers(&all[root[root[i]]], &all[i]) ? root[root[i]] : i;
        }
        if (root[i] != i) {
            twinCount += members[root[i]]++ ? 1 : 2;
            twinGroupCount += members[root[i]] == 1;
        }
    }
    if (!twinCount) {
        goto done;
    }
    twins = calloc((size_t)twinCount, sizeof(*twins));
    twinGroups = calloc((size_t)twinGroupCount, sizeof(*twinGroups));
    twinned = calloc((size_t)twinCount, sizeof(*twinned));
    of = malloc((size_t)twinCount * sizeof(*of));
    for (i = j = n = 0; i < count; i++) {
        TwinGroup *group;

        if (root[i] == i) {
            if (!members[i]) {
                members[i] = -1;
                continue;
            }
            twinGroups[n].first = j;
            j += members[i] + 1;
            members[i] = n++; /* (from here on its group, or -1) */
        }
        members[i] = members[root[i]];
        group = &twinGroups[members[i]];
        of[group->first + group->count++] = i;
    }
    ChooseTwins(all, count, members, of);
    for (n = 0; n < twinGroupCount; n++) {
        for (j = twinGroups[n].first; j < twinGroups[n].first + twinGroups[n].count; j++) {
            Twin *twin = &twins[j];

            twin->object = all[of[j]].object;
            twin->placed = twin->object->skeleton->relative;
            twin->group = n;
            for (t = 0; t < twinnedCount && twinned[t].object != twin->object; t++) {
            }
            if (t == twinnedCount) {
                twinned[t].object = twin->object;
                twinned[t].count = (u_short)twin->object->primitiveCount;
                twinned[t].of = calloc((size_t)twinned[t].count, sizeof(int));
                twinnedCount++;
            }
            twinned[t].of[all[of[j]].index] = j + 1;
        }
    }
done:
    free(list);
    free(all);
    free(swept);
    free(root);
    free(members);
    free(of);
}

void PortTwinsDrawing(int on)
{
    twinsOn = on;
}

const int *PortTwinsOf(Object *object)
{
    int i;

    for (i = 0; twinsOn && i < twinnedCount; i++) {
        if (twinned[i].object == object) {
            return twinned[i].count == (u_short)object->primitiveCount ? twinned[i].of : NULL;
        }
    }
    return NULL;
}

void PortTwinDrawn(int number, void *packet)
{
    int        at = number - 1, under;
    Twin      *twin = &twins[at];
    TwinGroup *group = &twinGroups[twin->group];
    uint32_t   now = GteFrameNumber();

    if (memcmp(&twin->placed, &twin->object->skeleton->relative, sizeof(MATRIX))) {
        return; /* its object has moved since */
    }
    twin->packet = packet;
    if (group->frame != now) {
        group->frame = now;
        group->shown = at;
        return;
    }
    if (group->shown == at) {
        return;
    }
    under = at < group->shown ? group->shown : at;
    group->shown = at < group->shown ? at : group->shown;
    *twins[under].packet &= 0x00FFFFFFu; /* emptied: the table passes over it */
}

/* ---- transforms ---- */

/* out = view composed with the 4096-scaled matrix and translation of `relative`. */
static void Compose(const PortView *view, const MATRIX *relative, PortView *out)
{
    PortView r;
    int i, j;

    for (i = 0; i < 3; i++) {
        for (j = 0; j < 3; j++) {
            r.m[i][j] = (view->m[i][0] * relative->m[0][j] + view->m[i][1] * relative->m[1][j] +
                         view->m[i][2] * relative->m[2][j]) / 4096.0;
        }
        r.t[i] = view->t[i] + view->m[i][0] * relative->t[0] + view->m[i][1] * relative->t[1] +
                 view->m[i][2] * relative->t[2];
    }
    *out = r;
}

/* The transform of a skeleton (its own and its supers', as GetSkeletonMatrix composes them), read only. */
static void SkeletonView(const Skeleton *skeleton, PortView *out)
{
    if (!skeleton->super) {
        PortView identity;
        int i, j;

        for (i = 0; i < 3; i++) {
            for (j = 0; j < 3; j++) {
                identity.m[i][j] = i == j;
            }
            identity.t[i] = 0;
        }
        Compose(&identity, &skeleton->relative, out);
        return;
    }
    SkeletonView(skeleton->super, out);
    Compose(out, &skeleton->relative, out);
}

static double depthBias = 1.0;

void PortFarDepthBias(double scale)
{
    depthBias = scale;
}

void PortFarProject(const PortView *view, double x, double y, double z, PortFarVertex *out)
{
    double h = (double)(u_short)GteReadControl(26);
    double cx = view->m[0][0] * x + view->m[0][1] * y + view->m[0][2] * z + view->t[0];
    double cy = view->m[1][0] * x + view->m[1][1] * y + view->m[1][2] * z + view->t[1];
    double cz = view->m[2][0] * x + view->m[2][1] * y + view->m[2][2] * z + view->t[2];
    int sx, sy;

    out->z = cz;
    out->rejected = 1;
    out->screen = 0;
    out->handle = 0;
    if (cz < h * 0.5 || cz < 1.0) {
        return; /* the GTE's divide overflow: too near */
    }
    out->x = GteReadControl(24) / 65536.0 + cx * h / cz;
    out->y = GteReadControl(25) / 65536.0 + cy * h / cz;
    if (out->x < -1024.0 || out->x >= 1024.0 || out->y < -1024.0 || out->y >= 1024.0) {
        return; /* beyond the GPU's coordinates */
    }
    sx = (int)floor(out->x);
    sy = (int)floor(out->y);
    out->screen = (sx & 0xFFFF) | (int)((u_int)sy << 16);
    out->rejected = 0;
    out->handle = GteRecordProjection((uint32_t)out->screen, (float)out->x, (float)out->y, (float)(cz * depthBias),
                                      GteFade(sqrt(cx * cx + cy * cy + cz * cz)));
    GteRecordView(out->handle, cx, cy, cz); /* frame interpolation (gte.h) */
}

void PortFarProjectCamera(double cx, double cy, double cz, PortFarVertex *out)
{
    double h = (double)(u_short)GteReadControl(26);
    int sx, sy;

    out->z = cz;
    out->x = GteReadControl(24) / 65536.0 + cx * h / cz;
    out->y = GteReadControl(25) / 65536.0 + cy * h / cz;
    sx = out->x < -1024.0 ? -1024 : out->x > 1023.0 ? 1023 : (int)floor(out->x);
    sy = out->y < -1024.0 ? -1024 : out->y > 1023.0 ? 1023 : (int)floor(out->y);
    out->screen = (sx & 0xFFFF) | (int)((u_int)sy << 16);
    out->rejected = 0;
    out->handle = GteRecordProjection((uint32_t)out->screen, (float)out->x, (float)out->y, (float)(cz * depthBias),
                                      GteFade(sqrt(cx * cx + cy * cy + cz * cz)));
    GteRecordView(out->handle, cx, cy, cz); /* frame interpolation (gte.h) */
}

void PortFarProjectAny(double cx, double cy, double cz, PortFarVertex *out)
{
    double nearZ = cz > PORT_FAR_NEAR ? cz : PORT_FAR_NEAR;
    double h = (double)(u_short)GteReadControl(26);
    int sx, sy;

    if (cz >= PORT_FAR_NEAR) {
        PortFarProjectCamera(cx, cy, cz, out);
        return;
    }
    /* (its place is libgpu's to work out, from the view-space position: this one stands in) */
    out->z = cz;
    out->x = GteReadControl(24) / 65536.0 + cx * h / nearZ;
    out->y = GteReadControl(25) / 65536.0 + cy * h / nearZ;
    sx = out->x < -1024.0 ? -1024 : out->x > 1023.0 ? 1023 : (int)floor(out->x);
    sy = out->y < -1024.0 ? -1024 : out->y > 1023.0 ? 1023 : (int)floor(out->y);
    out->screen = (sx & 0xFFFF) | (int)((u_int)sy << 16);
    out->rejected = 0;
    out->handle = GteRecordProjection((uint32_t)out->screen, (float)out->x, (float)out->y, (float)(cz * depthBias),
                                      GteFade(sqrt(cx * cx + cy * cy + cz * cz)));
    GteRecordView(out->handle, cx, cy, cz);
}

/* The checkpoint boards can use the far renderer before PortFarDraw. Reset
   once per game frame, before its first allocation or bucket insertion, so the
   main pass cannot overwrite packets already linked by those early drawings. */
static void BeginFarFrame(void)
{
    uint32_t now = GteFrameNumber();
    int screen = CurrentScreen & 1;

    if (arenaFrame[screen] != now) {
        /* The near table resolves four units. At the old 32-unit step,
           the front and back of a thin sign could share a bucket and
           reverse order as the camera moved. Fit the visible range to
           the existing table, leaving slot zero for the tail link. */
        int nearDistance, farDistance;

        farStep = FAR_STEP;
        if (PortOriginalTrackIsNew() && PortFadeRange(&nearDistance, &farDistance)) {
            farStep = fmax(4.0, (farDistance - FAR_START) / (FAR_BUCKETS - 2));
        }
        arenaFrame[screen] = now;
        arenaUsed[screen] = 0;
        ClearOTagR(farTable[screen], FAR_BUCKETS);
    }
}

u_long *PortFarSlot(int entry, double depth)
{
    int bucket;

    BeginFarFrame();
    if (entry >= 0 && entry < FAR_ENTRY) {
        return OT[CurrentScreen] + entry;
    }
    /* bucket 0 is the table's tail, which PortFarDraw links back into the game's table (AddPrims rewrites
       its link): whatever was put there would be cut off */
    /* With no fade in free camera, keep the near end precise but
       gradually widen the bins to fit even the far side of a circuit. */
    double delta = depth - FAR_START;
    double step = portFlight.active ? 4.0 + fmax(0, delta) / (FAR_BUCKETS - 2) : farStep;
    bucket = 1 + (int)(delta / step);
    bucket = bucket < 1 ? 1 : bucket >= FAR_BUCKETS ? FAR_BUCKETS - 1 : bucket;
    return farTable[CurrentScreen] + bucket;
}

char *PortFarAlloc(int bytes)
{
    char *p;

    BeginFarFrame();
    if (arenaUsed[CurrentScreen] + bytes > ARENA_BYTES) {
        return NULL;
    }
    p = arena[CurrentScreen] + arenaUsed[CurrentScreen];
    arenaUsed[CurrentScreen] += bytes;
    return p;
}

/* Near packets have their own storage, with the same frame lifetime as the far
   arena. Objects can be drawn both before and after PortFarDraw, so that pass
   must not make either arena's linked packets available for reuse. */
char *PortNearAlloc(int bytes)
{
    int      screen = CurrentScreen & 1;
    uint32_t now = GteFrameNumber();
    char    *p;

    if (!Enabled()) {
        return NULL;
    }
    if (nearFrame[screen] != now) {
        nearFrame[screen] = now;
        nearUsed[screen] = 0;
    }
    if (nearUsed[screen] + bytes > NEAR_BYTES) {
        return NULL;
    }
    p = nearArena[screen] + nearUsed[screen];
    nearUsed[screen] += bytes;
    return p;
}

void PortFarRelease(char *end)
{
    arenaUsed[CurrentScreen] = (int)(end - arena[CurrentScreen]);
}

/* ---- the pass ---- */

/* Whether a sphere about camera-space centre c might be on screen; with `behind`, also when it is that far behind the
   camera (seen from where the camera was a frame before: the pictures between two frames). */
static int MaybeVisible(const double c[3], double radius, double behind)
{
    if (GteFade(sqrt(c[0] * c[0] + c[1] * c[1] + c[2] * c[2]) - radius) <= 0.0f) {
        return 0; /* faded out entirely */
    }
    double h = (double)(u_short)GteReadControl(26);
    double z = c[2] + radius;

    if (behind > 0.0 && c[2] + radius + behind >= h * 0.5 && c[2] < radius + behind) {
        return 1; /* about the camera: the cone below says nothing there */
    }
    if (z < h * 0.5) {
        return 0;
    }
    /* the screen is 320x240 about the centre, and as much wider as widescreen adds: a cone twice as wide and high, as
       the pictures between two frames show the view a little before (an object leaving the screen at a turn popped
       out at its edge, with a cone a quarter wider) */
    return fabs(c[0]) - radius < z * ((320.0 + 2 * PortScreenMargin()) / h) && fabs(c[1]) - radius < z * (256.0 / h);
}

/* The view of world positions, as the track renderers have it: SetSkeletonTransform(camera->super), points +
   camera->relative.t. */
static void CameraView(TrackCamera *camera, PortView *view)
{
    Skeleton *camPos = camera->camPos;
    int i;

    SkeletonView(camPos->super, view);
    for (i = 0; i < 3; i++) {
        view->t[i] += view->m[i][0] * camPos->relative.t[0] + view->m[i][1] * camPos->relative.t[1] +
                      view->m[i][2] * camPos->relative.t[2];
    }
}

static void DrawFarTrack(TrackCamera *camera)
{
    PortView view;
    char *start;
    int i, k;

    CameraView(camera, &view);
    start = arena[CurrentScreen] + arenaUsed[CurrentScreen]; /* (the track's packets, for the shadows: libgpu.c) */
    for (i = 0; i < track->sectionCount; i++) {
        TrackSection *section = track->sections + i;
        double c[3];

        for (k = 0; k < 3; k++) {
            c[k] = view.m[k][0] * section->centre.vx + view.m[k][1] * section->centre.vy + view.m[k][2] * section->centre.vz +
                   view.t[k];
        }
        if (MaybeVisible(c, 4096.0 + section->globalRadius, PORT_FAR_BEHIND)) {
            PortTrackFar(section, &view);
        }
    }
    PortTrackPackets(start, arena[CurrentScreen] + arenaUsed[CurrentScreen]);
}

static void DrawFarScenery(void)
{
    Object *object;

    if (!trackObjects) {
        return;
    }
    PortExactDepth(PortOriginalTrackIsNew());
    PortTwinsDrawing(1);
    for (object = trackObjects[0]; object; object = object->next) {
        PortView view;

        {
            int complete;

            PortFarObjectDrawn(object, &complete);
            if (complete) {
                continue; /* the game drew all of it */
            }
        }
        SkeletonView(object->skeleton, &view);
        if (MaybeVisible(view.t, (double)object->extent, PORT_FAR_BEHIND)) { /* (beside the camera: as the track) */
            PortDrawObjectFar(object, &view, NULL);
        }
    }
    PortTwinsDrawing(0);
    PortExactDepth(0);
}

/* The ships the game left out for their distance, drawn as DrawShips draws the near ones. */
static void DrawFarShips(ShipData *ships, Object **shipShapes)
{
    int i;

    for (i = 0; i < 15; i++) {
        ShipData *ship = &ships[i];
        Object   *object;
        Skeleton  skeleton;
        PortView  view;
        Face     *face;
        u_char    flags;

        /* a time trial draws its own ship and the ghost, the two-player race the two players' ships (the other may be
           far ahead or behind) */
        if ((raceType == 1 && i != ownShip && i != ghostShip) || (raceType == 3 && i != ownShip && i != remoteShip)) {
            continue;
        }
        if (shipMarks[i] == frame || (ship->combatAttr & DESTROYED) || !ship->nearTrkSect ||
            (ship->attr & (REMOTE_VIEW | VIEW_IN)) == VIEW_IN) {
            continue;
        }
        object = shipShapes[ship->highResTableIndex];
        skeleton = *object->skeleton;
        SetSkeletonPosition(&skeleton, ship->ppivot.vx, ship->ppivot.vy, ship->ppivot.vz);
        SetSkeletonDirectionHPR(&skeleton, ship->hdg, ship->pitch, ship->roll);
        SkeletonView(&skeleton, &view);
        if (!MaybeVisible(view.t, (double)object->extent + 1024.0, 0.0)) {
            continue;
        }
        /* lit by the colour of the track face beside it */
        face = track->faces + ship->nearTrkSect->faceStart;
        do {
            flags = face->flags;
            face++;
        } while (!(flags & 1));
        face--;
        if (!(ship->attr & LSIDE)) {
            face++;
        }
        farShips |= 1 << i;
        PortInterpInstance(i); /* frame interpolation: the ship's drawing, as DrawShips gives it */
        if (raceType == 1 && i == ghostShip) {
            InitTransShip(object, 1); /* the ghost is see-through, as DrawShips draws it */
            PortDrawObjectFar(object, &view, (const CVECTOR *)&face->red);
            InitTransShip(object, 0);
        } else {
            PortDrawObjectFar(object, &view, (const CVECTOR *)&face->red);
        }
        PortInterpInstance(-1);
    }
}

/* Whether (u, v) is inside the triangle a, b, c (either winding). */
static int InTriangle(const double a[2], const double b[2], const double c[2], double u, double v)
{
    double d1 = (b[0] - a[0]) * (v - a[1]) - (b[1] - a[1]) * (u - a[0]);
    double d2 = (c[0] - b[0]) * (v - b[1]) - (c[1] - b[1]) * (u - b[0]);
    double d3 = (a[0] - c[0]) * (v - c[1]) - (a[1] - c[1]) * (u - c[0]);

    return (d1 >= 0 && d2 >= 0 && d3 >= 0) || (d1 <= 0 && d2 <= 0 && d3 <= 0);
}

/* Whether the point is over a road face (flags & 1) of the section: within its corners seen along the face's normal,
   and near its plane (not a road crossing far above or below). */
static int OverRoad(const TrackSection *section, double x, double y, double z)
{
    int i, k;

    for (i = 0; i < section->faceCount; i++) {
        const Face *face = track->faces + section->faceStart + i;
        double corner[4][2], n[3] = {face->normal.vx, face->normal.vy, face->normal.vz}, u, v, height;
        int axis = fabs(n[0]) > fabs(n[1]) ? (fabs(n[0]) > fabs(n[2]) ? 0 : 2) : (fabs(n[1]) > fabs(n[2]) ? 1 : 2);
        const VECTOR *first = &track->vertices[face->vertex[0]];

        if (!(face->flags & 1)) {
            continue;
        }
        height = ((x - first->vx) * n[0] + (y - first->vy) * n[1] + (z - first->vz) * n[2]) / 4096.0;
        if (fabs(height) > 1000.0) {
            continue;
        }
        for (k = 0; k < 4; k++) {
            const VECTOR *p = &track->vertices[face->vertex[k]];
            double w[3] = {p->vx, p->vy, p->vz};

            corner[k][0] = w[axis == 0 ? 1 : 0];
            corner[k][1] = w[axis == 2 ? 1 : 2];
        }
        u = axis == 0 ? y : x;
        v = axis == 2 ? y : z;
        /* (the quad's corners in either order: its four triangles cover it) */
        if (InTriangle(corner[0], corner[1], corner[2], u, v) || InTriangle(corner[0], corner[2], corner[3], u, v) ||
            InTriangle(corner[0], corner[1], corner[3], u, v) || InTriangle(corner[1], corner[2], corner[3], u, v)) {
            return 1;
        }
    }
    return 0;
}

int PortShadowOnRoad(const ShipData *ship, double x, double y, double z)
{
    const TrackSection *section = ship->nearTrkSect;
    int i;

    if (!track || !section) {
        return 1;
    }
    if (OverRoad(section, x, y, z) || OverRoad(section->prevSection.ptr, x, y, z) ||
        OverRoad(section->nextSection.ptr, x, y, z)) {
        return 1;
    }
    if (section->junction.index != -1 && OverRoad(section->junction.ptr, x, y, z)) {
        return 1;
    }
    /* two sections on: a ship at the end of one, its shadow reaching into the next but one */
    for (i = 0; i < 2; i++) {
        section = i ? ship->nearTrkSect->prevSection.ptr->prevSection.ptr : ship->nearTrkSect->nextSection.ptr->nextSection.ptr;
        if (OverRoad(section, x, y, z)) {
            return 1;
        }
    }
    return 0;
}

/* The key of point k of a ship's shadow grid (frame interpolation: the near and the far view's alike). */
static uint64_t ShadowKey(const ShipData *ship, int k)
{
    return GteKeyMix(GteKeyMix((uint64_t)(uintptr_t)ship, 0x534841444FFull), (uint64_t)k) | GTE_KEY_MOVING;
}

/* Point k of the 5 x 5 grid between a shadow's corners. */
static void ShadowPoint(const VECTOR corner[4], int k, double p[3])
{
    double s = (k % 5) / 4.0, t = (k / 5) / 4.0;

    p[0] = (1 - t) * ((1 - s) * corner[0].vx + s * corner[1].vx) + t * ((1 - s) * corner[2].vx + s * corner[3].vx);
    p[1] = (1 - t) * ((1 - s) * corner[0].vy + s * corner[1].vy) + t * ((1 - s) * corner[2].vy + s * corner[3].vy);
    p[2] = (1 - t) * ((1 - s) * corner[0].vz + s * corner[1].vz) + t * ((1 - s) * corner[2].vz + s * corner[3].vz);
}

void PortShadowGrid(TrackCamera *camera, const ShipData *ship, const VECTOR corner[4], const int *x, const int *y,
                    uint32_t handles[25])
{
    PortView view;
    double   h = (double)(u_short)GteReadControl(26);
    int      k, r;

    CameraView(camera, &view);
    for (k = 0; k < 25; k++) {
        double p[3], c[3], nearZ;

        ShadowPoint(corner, k, p);
        for (r = 0; r < 3; r++) {
            c[r] = view.m[r][0] * p[0] + view.m[r][1] * p[1] + view.m[r][2] * p[2] + view.t[r];
        }
        /* (in front of the camera or not: libgpu cuts a polygon at the near plane from the view-space positions) */
        nearZ = c[2] > PORT_FAR_NEAR ? c[2] : PORT_FAR_NEAR;
        GteKeyNext(0, ShadowKey(ship, k));
        handles[k] = GteRecordProjection((u_short)x[k] | (uint32_t)(u_short)y[k] << 16,
                                         (float)(GteReadControl(24) / 65536.0 + c[0] * h / nearZ),
                                         (float)(GteReadControl(25) / 65536.0 + c[1] * h / nearZ), (float)c[2],
                                         GteFade(sqrt(c[0] * c[0] + c[1] * c[1] + c[2] * c[2])));
        GteRecordView(handles[k], c[0], c[1], c[2]);
    }
}

void PortShadowDrawn(int ship)
{
    if (shadowFrame != frame) {
        shadowFrame = frame;
        shadowShips = 0;
    }
    shadowShips |= 1 << ship;
}

/* The shadows of the ships drawn this frame that DrawShadow gave none: it gives one only to a ship DrawShips drew
   itself the frame before (within 9600 of the camera and ahead of it), and the far view draws the rest. Laid as
   DrawShadow lays them, on the track face under the ship, in its quads (unused this frame), the grid placed in the
   world rather than halved on the screen. */
static void DrawFarShadows(TrackCamera *camera, ShipData *ships)
{
    PortView view;
    int      i;

    if (!shadowData) {
        return;
    }
    CameraView(camera, &view);
    for (i = 0; i < 15; i++) {
        ShipData      *ship = &ships[i];
        Shadow        *shadow = &shadowData[i];
        VECTOR         corner[4], facePoint;
        PortFarVertex  grid[25];
        Face          *face;
        u_char         flags;
        int            k, row, col, entry[3];

        if (!(farShips & (1 << i)) && shipMarks[i] != frame) {
            continue; /* not drawn */
        }
        if ((shadowFrame == frame && (shadowShips & (1 << i))) || (ship->attr & FLYING) ||
            (ship->combatAttr & DESTROYED) || !ship->nearTrkSect || (raceType == 1 && i != ownShip) ||
            (raceType == 3 && i != ownShip && i != remoteShip)) {
            continue; /* (as the game's: none for a ship in the air, nor for a time trial's ghost) */
        }
        face = track->faces + ship->nearTrkSect->faceStart;
        do {
            flags = face->flags;
            face++;
        } while (!(flags & 1));
        face--;
        for (k = 0; k < 4; k++) {
            int nose = k < 2 ? 1 : -1, wing = k & 1 ? 1 : -1;

            corner[k].vx = ship->ppivot.vx + nose * ((ship->unitVecNose.vx * 3) >> 5) + wing * (ship->unitVecWing.vx >> 4);
            corner[k].vy = ship->ppivot.vy + nose * ((ship->unitVecNose.vy * 3) >> 5) + wing * (ship->unitVecWing.vy >> 4);
            corner[k].vz = ship->ppivot.vz + nose * ((ship->unitVecNose.vz * 3) >> 5) + wing * (ship->unitVecWing.vz >> 4);
        }
        facePoint.vx = track->vertices[face->vertex[0]].vx;
        facePoint.vy = track->vertices[face->vertex[0]].vy;
        facePoint.vz = track->vertices[face->vertex[0]].vz;
        for (k = 0; k < 4; k++) {
            int alpha = PlaneLineCollision(facePoint, corner[k], face->normal);

            corner[k].vx -= (alpha * face->normal.vx) >> 12;
            corner[k].vy -= (alpha * face->normal.vy) >> 12;
            corner[k].vz -= (alpha * face->normal.vz) >> 12;
        }
        for (k = 0; k < 25; k++) {
            double p[3];

            ShadowPoint(corner, k, p);
            GteKeyNext(0, ShadowKey(ship, k));
            PortFarProject(&view, p[0], p[1], p[2], &grid[k]);
            if (grid[k].rejected) {
                break;
            }
        }
        if (k < 25) {
            continue;
        }
        /* sorted as DrawShadow sorts them: its two rows nearest the nose by the nose's left corner, the rest by the
           tail's (RotTransPers's depth: a quarter of the view depth) */
        entry[0] = (int)(grid[0].z / 4.0) - 175;
        entry[0] = entry[0] < 0 ? 0 : entry[0];
        entry[1] = entry[0] - 20 < 0 ? 0 : entry[0] - 20;
        entry[2] = (int)(grid[20].z / 4.0) - 100;
        entry[2] = entry[2] < 0 ? 0 : entry[2];
        for (row = 0; row < 4; row++) {
            for (col = 0; col < 4; col++) {
                POLY_FT4 *poly = &shadow->quad[row * 4 + col][CurrentScreen];
                int       g = row * 5 + col, e = entry[row < 2 ? row : 2];
                double    s = (col + 0.5) / 4.0, t = (row + 0.5) / 4.0;

                if (!PortShadowOnRoad(ship,
                                      (1 - t) * ((1 - s) * corner[0].vx + s * corner[1].vx) + t * ((1 - s) * corner[2].vx + s * corner[3].vx),
                                      (1 - t) * ((1 - s) * corner[0].vy + s * corner[1].vy) + t * ((1 - s) * corner[2].vy + s * corner[3].vy),
                                      (1 - t) * ((1 - s) * corner[0].vz + s * corner[1].vz) + t * ((1 - s) * corner[2].vz + s * corner[3].vz))) {
                    continue; /* (as DrawShadow: off the road) */
                }

                *(int *)&poly->x0 = grid[g].screen;
                *(int *)&poly->x1 = grid[g + 1].screen;
                *(int *)&poly->x2 = grid[g + 5].screen;
                *(int *)&poly->x3 = grid[g + 6].screen;
                GteBindPrecise(&poly->x0, grid[g].handle);
                GteBindPrecise(&poly->x1, grid[g + 1].handle);
                GteBindPrecise(&poly->x2, grid[g + 5].handle);
                GteBindPrecise(&poly->x3, grid[g + 6].handle);
                AddPrim(PortFarSlot(e, e * 4.0), poly);
            }
        }
    }
}

void PortFarDraw(TrackCamera *camera, ShipData *ships, Object **shipShapes)
{
    if (!Enabled() || !track) {
        frame++;
        return;
    }
    BeginFarFrame();
    farShips = 0;
    if (ships || (!portFlight.studio.model && !portFlight.hideRoad)) DrawFarTrack(camera);
    if (ships || (!portFlight.studio.model && !portFlight.hideScene)) DrawFarScenery();
    if (ships) {
        DrawFarShips(ships, shipShapes);
        DrawFarShadows(camera, ships);
    }
    AddPrims(OT[CurrentScreen] + FAR_ENTRY, farTable[CurrentScreen] + FAR_BUCKETS - 1, farTable[CurrentScreen]);
    frame++;
}

void PortFarObject(Object *object)
{
    PortView view;
    int      complete;

    if (!Enabled() || !track) {
        return;
    }
    PortFarObjectDrawn(object, &complete);
    if (complete) {
        return;
    }
    SkeletonView(object->skeleton, &view);
    if (MaybeVisible(view.t, (double)object->extent, PORT_FAR_BEHIND)) {
        PortDrawObjectFar(object, &view, NULL);
    }
}

void PortFarFlared(int ship)
{
    if (ship >= 0 && ship < 15) {
        farShips &= ~(1 << ship);
    }
}

u_long *PortFlareSlot(int distance)
{
    return flareSlot ? flareSlot : OT[CurrentScreen] + (distance >> 1);
}

/* The engine flares of the ships the far view drew, where DrawTrail puts a near ship's: where its trail's newest
   segment would be, the size and the table entry from that point's depth less 160 (RotTransPers3's average). */
void PortFarFlares(TrackCamera *camera)
{
    PortView view;
    int      i;

    if (!farShips || sillyShips || !PortFarFlaresEnabled()) {
        farShips = 0;
        return;
    }
    CameraView(camera, &view);
    for (i = 0; i < 15; i++) {
        ShipData      *at = &shipIndex[i];
        PortFarVertex  centre;
        int            distance;

        if (!(farShips & (1 << i))) {
            continue;
        }
        /* where its trail's newest segment would be (UpdateShipTrails): the game keeps no trail for a ship out of
           its view, and the trail's last segment was left where the ship went out of it (a flare stood there) */
        GteKeyNext(0, GteKeyMix((uint64_t)(uintptr_t)at, 0x464152464Cull) | GTE_KEY_MOVING); /* frame interpolation */
        PortFarProject(&view, at->ppivot.vx - ((at->unitVecNose.vx * 420) >> 12),
                       at->ppivot.vy - ((at->unitVecNose.vy * 420) >> 12) - 15,
                       at->ppivot.vz - ((at->unitVecNose.vz * 420) >> 12), &centre);
        if (centre.rejected) {
            continue;
        }
        distance = (int)(centre.z * 3.0 * (short)GteReadControl(29) / 4096.0) - 160; /* ZSF3: RotTransPers3's OTZ */
        if (distance < 0) {
            distance = 0;
        }
        flareSlot = PortFarSlot(distance >> 1, (distance >> 1) * 4.0);
        {
            /* its size: speed * 8 / distance (DrawFlare), not below the 2 of a flare at the edge of the game's range
               (beyond it the flare would round away to nothing) */
            ShipData *ship = &shipIndex[i];
            int speed = (i != ownShip || !(ship->attr & RACING)) ? ship->speed >> 1 : ship->thrust >> 5;
            int sizeDistance = speed * 4 > 0 && distance > speed * 4 ? speed * 4 : distance;

            PortFlareCentre(centre.handle);
            DrawFlare((short)(centre.screen & 0xFFFF), (short)(centre.screen >> 16), sizeDistance, i);
        }
        flareSlot = NULL;
    }
    farShips = 0;
}

/* The distance fade: the settings' range (WIPEOUT_FADE "near,far" in world units, or 0 for none),
   64000 to 96000 by default; none without the far view (the console's own distance). */
void PortFade(int on)
{
    int nearDistance, farDistance, fade = PortFadeRange(&nearDistance, &farDistance);

    GteSetFade(on && fade && Enabled(), nearDistance, farDistance);
}
