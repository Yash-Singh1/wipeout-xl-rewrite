/* Port: the original Wipeout's tracks, Wipeout 64's and the port's own (portnew.c), raced as guests in Talon's Reach's slot (see
   platform/original.c).

   The RACING CLASS menu has a fifth line, WIPEOUT, when the player's copy of the original or of Wipeout 64
   has been found (the debug console's Files tab) and the race is an arcade race or a time trial. On it LEFT
   and RIGHT go through their tracks (the original's each raced at the class it was made for, Venom or
   Rapier; Wipeout 64's at Rapier). A chosen
   track takes the place of Talon's Reach (trackNum 0, folder 1): the platform answers the game's reads of
   that track's files with ones made from the original's, and the slot's start line, sky height and
   droid section are the guest's until an XL track is chosen again. Its times are not records: the
   records and medals of Talon's Reach stay its own. */
#include "functions.h"
#include "menus.h"
#include "effects.h"
#include "ttf.h"
#include "portfar.h"
#include "portorig.h"
#include "portnew.h"
#include "racectrl.h"
#include "port_widen.h"
#include "sparks.h"
#include "../../platform/n64look.h"
#include <math.h>

extern s32       raceType;
extern short     startLinePos[];
extern int       skyPos[];
extern SideTable droidPickTable;
extern MenuEntry *menu;
extern short     CurrentScreen;
extern Texture  *textureTable[];

#define HOST_TRACK  0 /* trackNum: Talon's Reach */
#define HOST_FOLDER 1 /* actTrackNum: its folder, track01 */
#define WIPEOUT_OPTION 4 /* the originals' and Wipeout 64's */
#define CONCEPT_OPTION 5 /* the port's own (portnew.c) */

extern short     pitLaneSection1[], pitLaneSection2[];
extern TrackData *track;
extern int       attractShip, snowCount;

/* Wipeout 64's tracks: the section before the pit lane where its arrow hangs, and whether that points left. */
static const struct { short section, left; } pitSigns64[] = {{6, 0}, {6, 0}, {6, 1}, {6, 0}, {15, 1}, {6, 1}, {358, 1}};
#define KNOWN64(i) ((i) >= 0 && (i) < 7)

/* A line's tracks: its first guest and how many. */
static int LineFirst(int option)
{
    return option == WIPEOUT_OPTION ? 0 : PortOriginalTrackCount();
}

static int LineCount(int option)
{
    return option == WIPEOUT_OPTION ? PortOriginalTrackCount() : PortNewTrackCount();
}

static int LineOffered(int option)
{
    return LineCount(option) > 0 && (raceType == 0 || raceType == 1);
}

static int   saved;
static short savedStartLine, savedPick, savedPit[2];
static int   savedSky;

/* Chooses an original track (index in PortOriginalTrack's list) or none (-1) for the next race. */
void PortOriginalChoose(int index)
{
    PortOriginalTrackSelect(index);
    if (index >= 0) {
        if (!saved) {
            savedStartLine = startLinePos[HOST_FOLDER];
            savedSky = skyPos[HOST_TRACK];
            savedPick = droidPickTable.value[HOST_TRACK];
            savedPit[0] = pitLaneSection1[HOST_TRACK];
            savedPit[1] = pitLaneSection2[HOST_TRACK];
            saved = 1;
        }
        startLinePos[HOST_FOLDER] = (short)PortOriginalStartLine();
        skyPos[HOST_TRACK] = PortOriginalSkyY();
        droidPickTable.value[HOST_TRACK] = (short)PortOriginalStartLine();
        pitLaneSection1[HOST_TRACK] = savedPit[0];
        pitLaneSection2[HOST_TRACK] = savedPit[1];
        if (KNOWN64(PortOriginal64Index())) droidPickTable.value[HOST_TRACK] = pitSigns64[PortOriginal64Index()].section;
        if (PortOriginalTrackIsNew()) {
            /* its pit lane: the two sections of the road it leaves from, and the droid's arrow before them */
            int pit = PortNewTrackPit(0);

            pitLaneSection1[HOST_TRACK] = (short)(pit ? pit : -1);
            pitLaneSection2[HOST_TRACK] = (short)(pit ? PortNewTrackPit(1) : -1);
            if (pit) {
                droidPickTable.value[HOST_TRACK] = (short)(pit - 2);
            }
        }
    } else if (saved) {
        startLinePos[HOST_FOLDER] = savedStartLine;
        skyPos[HOST_TRACK] = savedSky;
        droidPickTable.value[HOST_TRACK] = savedPick;
        pitLaneSection1[HOST_TRACK] = savedPit[0];
        pitLaneSection2[HOST_TRACK] = savedPit[1];
        saved = 0;
    }
}

/* A race begins: Talon's Reach's own values again if no original track is chosen any more (the player
   chose another copy of the original in the debug console meanwhile). */
void PortOriginalRaceBegins(void)
{
    if (PortOriginalTrack() < 0) {
        PortOriginalChoose(-1);
    }
}

/* The class menu's line moved up (step -1) or down (+1) from current over the lines shown: the classes
   (the fourth only when unlocked), CONCEPT (the port's own tracks) and WIPEOUT. */
int PortClassMove(int current, int step, int classCount)
{
    int lines[6], count = 0, i, at = 0;

    for (i = 0; i < classCount; i++) {
        lines[count++] = i;
    }
    if (LineOffered(CONCEPT_OPTION)) {
        lines[count++] = CONCEPT_OPTION;
    }
    if (LineOffered(WIPEOUT_OPTION)) {
        lines[count++] = WIPEOUT_OPTION;
    }
    for (i = 0; i < count; i++) {
        if (lines[i] == current) {
            at = i;
        }
    }
    at += step;
    if (at < 0) {
        at = 0;
    }
    if (at >= count) {
        at = count - 1;
    }
    return lines[at];
}

/* The row of a line of the class menu: CONCEPT and WIPEOUT below the classes shown. */
int PortClassRow(int option)
{
    int row = menu[2].options[3].enabled ? 4 : 3;

    return option < WIPEOUT_OPTION ? option : option == CONCEPT_OPTION ? row : row + LineOffered(CONCEPT_OPTION);
}

/* The guest the class menu's line and track stand for. */
int PortOriginalGuestOf(const MenuSelection *selection)
{
    return LineFirst(selection->current) + selection->trackSelection;
}

/* The class menu on the CONCEPT and WIPEOUT lines: how many tracks LEFT and RIGHT go through, and (draw) the track
   chosen, its name and class. Returns 1 when one of them is the current line (the menu shows the guest
   instead of an XL track). */
int PortOriginalClassMenu(MenuSelection *selection, short *trackCount, int draw)
{
    static const char *const classes[] = {"VECTOR", "VENOM", "RAPIER", "PHANTOM"};
    char text[40];
    int option;

    for (option = WIPEOUT_OPTION; option <= CONCEPT_OPTION; option++) {
        menu[2].options[option].enabled = (short)LineOffered(option);
        if (selection->current == option && !LineOffered(option)) {
            selection->current = 0; /* (no longer offered) */
        }
    }
    if (selection->current < WIPEOUT_OPTION) {
        PortOriginalChoose(-1);
        return 0;
    }
    *trackCount = (short)LineCount(selection->current);
    if (selection->trackSelection >= *trackCount) {
        selection->trackSelection = *trackCount - 1;
    }
    if (selection->trackSelection < 0) {
        selection->trackSelection = 0;
    }
    if (!draw) {
        return 1;
    }
    PortOriginalChoose(PortOriginalGuestOf(selection));
    selection->trackNum = HOST_TRACK;
    selection->actTrackNum = HOST_FOLDER;
    selection->shipClass = (char)PortOriginalTrackClass(PortOriginalGuestOf(selection));
    if (selection->current == CONCEPT_OPTION) {
        PrintCX((u_char *)"CONCEPT", 68, 186);
        Print((u_char *)PortNewTrackText(), 120, 182, 8);
    } else {
        PrintCX((u_char *)"ORIGINAL", 68, 186);
        sprintf(text, "FROM %s", PortOriginalTrackGame(PortOriginalGuestOf(selection)));
        Print((u_char *)text, 120, 182, 8);
    }
    sprintf(text, "%s CLASS  TRACK %d OF %d", classes[selection->shipClass & 3], selection->trackSelection + 1, *trackCount);
    Print((u_char *)text, 120, 189, 8);
    return 1;
}

/* The guests' track menu models (the original's common/track.prm and Wipeout 64's, served as origtrk.prm:
   platform/original.c), loaded with the menus' own models when the player's copies are in use. */
#define GUEST_MODELS 48 /* (LoadModel fills as many as the file has: the original's and Wipeout 64's seven) */
static Object *originalModels[GUEST_MODELS];
static int originalModelCount;
void LoadModel(Object **modelShapes, char *fileName);

/* The port's own tracks' models, loaded when the menus first offer them: as they open, or once the player turns the
   tracks on in the debug console. */
#define CONCEPT_MODELS 17 /* (NEW_TRACK_LIMIT, and a NULL after them) */
static Object *conceptModels[CONCEPT_MODELS];

static void ConceptModelsLoad(void)
{
    if (!conceptModels[0] && PortNewHasModels()) {
        HeapBlock *before = heap;

        LoadModel(conceptModels, "newtrk");
        heap = before;
    }
}

static short pictureBase = -1; /* the original's pictures of its circuits: the first's texture, or -1 */

void PortOriginalModelsLoad(void)
{
    int i;

    originalModelCount = 0;
    memset(originalModels, 0, sizeof(originalModels));
    memset(conceptModels, 0, sizeof(conceptModels));
    pictureBase = -1;
    if (PortNewTrackCount()) {
        ConceptModelsLoad();
    }
    if (PortOriginalHasPictures()) {
        pictureBase = (short)TextureTableCount;
        LoadCmpFiles(LoadCompressedTextureSequence("c:\\wipeout2\\common\\origpics.cmp"));
    }
    if (!PortOriginalHasModels()) {
        return;
    }
    LoadModel(originalModels, "origtrk");
    for (i = 0; i < GUEST_MODELS && originalModels[i]; i++) {
        originalModelCount++;
    }
}

/* The picture of the WIPEOUT line's track in the class menu, as its own game's track menu showed it (the original
   Wipeout's; Wipeout 64's have their models): 1 when it was drawn. */
int PortOriginalDrawPicture(int index, int x, int y)
{
    static POLY_FT4 picture[2];
    POLY_FT4 *p = &picture[CurrentScreen];
    int number = PortOriginalTrackPicture(index);
    Texture *texture;

    if (pictureBase < 0 || number < 0) {
        return 0;
    }
    texture = textureTable[pictureBase + number];
    SetPolyFT4(p);
    p->r0 = p->g0 = p->b0 = 128;
    p->x0 = p->x2 = (short)x;
    p->x1 = p->x3 = (short)(x + texture->textureW * 2);
    p->y0 = p->y1 = (short)y;
    p->y2 = p->y3 = (short)(y + texture->textureH);
    p->u0 = p->u2 = (u_char)texture->u0;
    p->u1 = p->u3 = (u_char)(texture->u1 + 1);
    p->v0 = p->v1 = (u_char)texture->v0;
    p->v2 = p->v3 = (u_char)(texture->v2 + 1);
    p->tpage = texture->tsb;
    p->clut = texture->cba;
    AddPrim(OT[CurrentScreen], p);
    return 1;
}

/* The model of the WIPEOUT line's track, or NULL. */
Object *PortOriginalModel(int index)
{
    const char *name = PortOriginalTrackModel(index);
    int i;

    /* (the port's own by their place, not their names, which the discs' could share) */
    if (index >= PortOriginalTrackCount()) {
        ConceptModelsLoad();
        return conceptModels[index - PortOriginalTrackCount()];
    }
    for (i = 0; name && i < originalModelCount; i++) {
        if (!strncmp(originalModels[i]->name, name, 15)) {
            return originalModels[i];
        }
    }
    return NULL;
}

/* Back in the class menu after a race on an original track: its line and track again. */
void PortOriginalMenuRestore(MenuSelection *selection)
{
    int option = PortOriginalTrackIsNew() ? CONCEPT_OPTION : WIPEOUT_OPTION;

    if (PortOriginalTrack() >= 0 && LineOffered(option)) {
        selection->current = (short)option;
        selection->trackSelection = (short)(PortOriginalTrack() - LineFirst(option));
    }
}

/* In the menus, every frame: the player turned the port's own tracks off (the debug console) with one of them chosen.
   The next race is then on the first XL track. */
void PortOriginalMenuCheck(ConfigData *config)
{
    if (PortOriginalTrackIsNew() && !PortNewTrackCount()) {
        PortOriginalChoose(-1);
        config->shipClass = 0;
        config->trackNum = HOST_TRACK;
        config->actTrackNum = HOST_FOLDER;
        menu[MENU_RACING_CLASS].selection = menu[MENU_VECTOR_TRACK].selection = 0;
    }
}

/* The name of the track of the coming race (a guest's in Talon's Reach's folder). */
char *PortRaceTrackName(short actTrackNum)
{
    if (actTrackNum == HOST_FOLDER && PortOriginalTrack() >= 0) {
        return (char *)PortOriginalTrackName(PortOriginalTrack());
    }
    return GetTrackName(actTrackNum, 0, 0, 0);
}

/* The track's surface textures go to the first slots of the texture table, below the ones the game loaded at its
   start and keeps (the HUD's and the menus' fonts first, at slot 0x113, main.c): as many slots as XL's own
   libraries need. A guest's with more (Wipeout 64's Sokana, Dyroness and Machaon II: 15 tiles of 21 pieces each)
   would overwrite those, and the race's own textures would then overwrite its last tiles: it goes after the
   textures loaded so far instead (the table has room for it, game/data), and its tiles name their pieces there. */
#define LIBRARY_SLOTS 0x113
static short libraryBase;

/* Where the track's library is loaded (into the texture table): its first slot. */
short PortOriginalLibraryBase(short loaded)
{
    libraryBase = PortOriginalTrack() >= 0 && PortOriginalLibraryTextures() > LIBRARY_SLOTS ? loaded : 0;
    return libraryBase;
}

/* The library and its tiles loaded: the tiles' pieces where it went, and the slot the race's other textures follow
   from (as the game's own, the slot they followed from before). */
short PortOriginalLibraryPlaced(TexTemplate *tiles, short tileCount, short loaded)
{
    int i, k;

    if (!libraryBase) {
        return loaded;
    }
    for (i = 0; i < tileCount; i++) {
        for (k = 0; k < 16; k++) {
            tiles[i].tex16[k] += libraryBase;
        }
        for (k = 0; k < 4; k++) {
            tiles[i].tex4[k] += libraryBase;
        }
        tiles[i].tex1[0] += libraryBase;
    }
    return (short)TextureTableCount;
}

/* ---- the original's scenery ----

   A track of the original Wipeout (not Wipeout 64's) looks as in its own race. Its start gantries ("start...")
   light their three lamps one by one for the count, red at two, amber at one and green at go (the original's
   code, which XL kept, ColourStartBoom, but no longer called); its warning beacon ("redl...") pulses and
   its oil pumps ("donkey...") nod. Silverstream Rapier's sky changes colour. XL's own markers are not drawn
   over it: the droids with the start lights, the lap boards and the checkpoint signs, and the white of its
   checkpoint sections (dynam.c). */

#define MAX_BEACONS 8
#define MAX_PUMPS   8

static Object *beacons[MAX_BEACONS], *pumps[MAX_PUMPS];
static int     beaconCount, pumpCount, sceneryFrame;
static struct AuroraFace {
    GT4 *polygon;
    unsigned char corners;
} aurora[80];
static int auroraCount;

static void InitGuestAurora(Object *sky)
{
    Poly poly;
    int i;
    poly.prim = sky->primitives;
    for (i = 0; i < (u_short)sky->primitiveCount; i++) {
        if (poly.prim->type == TypeGT3) {
            poly.gt3++;
        } else if (poly.prim->type == TypeGT4) {
            int y = sky->vertices[poly.gt4->coords[0]].vy;
            if (y < -6000 && auroraCount < 80) {
                aurora[auroraCount].polygon = poly.gt4;
                /* Leave the lower edge and the top cap at their original colours. */
                aurora[auroraCount++].corners = (unsigned char)(y > -6800 ? 3 : y < -11000 ? 12 : 15);
            }
            poly.gt4++;
        } else {
            break; /* The original sky contains only GT3 and GT4 polygons. */
        }
    }
}

static void PumpPose(Object *object, int tick, FlightPose *pose)
{
    pose->rotation[0] = (rsin(tick * 20) >> 3) * (360.0 / 4096);
}

static void RotorPose(Object *object, int tick, FlightPose *pose)
{
    pose->rotation[1] = -tick * 32 * (360.0 / 4096);
}

static void BeaconFrame(Object *object, int tick)
{
    if (!object) return;
    int red = (rsin((short)((uint32_t)tick * 140)) >> 5) + 128;
    GT4 *face = (GT4 *)object->primitives;
    for (int k = 0; k < 4; k++) {
        face->colour[k].r = red > 255 ? 255 : red;
        face->colour[k].g = face->colour[k].b = 0;
    }
}

static void TextureFrame64(Object *object, int tick)
{
    PortOriginalSeek(object ? tick : sceneryFrame * 30 / (portPal ? 25 : 30));
}

static void SignFrame64(Object *object, int tick)
{
    if (!object) return;
    FT4 *face = (FT4 *)object->primitives;
    face->colour.r = face->colour.g = face->colour.b = tick % 20 < 10 ? 128 : 64;
}

static Object *auroraSky;

static void AuroraFrame(Object *object, int tick)
{
    if (!object) return;
    for (int i = 0; i < auroraCount; i++) {
        ptrdiff_t offset = (char *)aurora[i].polygon - (char *)auroraSky->primitives;
        GT4 *face = (GT4 *)((char *)object->primitives + offset);
        for (int k = 0; k < 4; k++) {
            if (aurora[i].corners & (1 << k)) {
                int phase = face->coords[k] * (tick & 4095);
                face->colour[k].r = (u_char)((rsin(phase) >> 6) + 190);
                face->colour[k].g = (u_char)((rsin(phase + face->coords[k] * 54) >> 6) + 190);
                face->colour[k].b = (u_char)((rsin(phase + face->coords[k] * 39) >> 6) + 190);
            }
        }
    }
}

static void MoveOriginalScenery(int tick)
{
    for (int i = 0; i < beaconCount; i++) BeaconFrame(beacons[i], tick);
    int angle = rsin((short)((uint32_t)(tick - 1) * 20)) >> 3;
    for (int i = 0; i < pumpCount; i++) SetSkeletonDirection(pumps[i]->skeleton, angle, 0, 0);
    if (auroraCount) AuroraFrame(auroraSky, tick);
}

/* The N64's moving structures. Positions use XL's full track units; the N64 halves them on load. */
typedef struct GuestMover {
    Object *object;
    VECTOR origin;
    int phase, random;
} GuestMover;
enum { SIGN_RIGHT, SIGN_FRAME, SIGN_START, SIGN_LEFT, SIGN_FINISH,
       SIGN_CLOSED, SIGN_CHECKPOINT, SIGN_HOUSING, SIGN_COUNT };
static Object *rotors[3], *signParts[SIGN_COUNT];
static int rotorCount;
static GuestMover carts[3], claws[2];
static uint32_t sceneryRandom;
#define MAX_TURBINES 13
static Object *turbines[MAX_TURBINES];
static int turbineCount;

/* Dyroness's turbines roll about one axis, the first eight one way and the rest the other. */
#define TURBINE_HEADING 158
#define TURBINE_SPEED 75
static int TurbineRoll(int i, int tick)
{
    return ((i < 8 ? TURBINE_SPEED : -TURBINE_SPEED) * tick) & 4095;
}

static void TurbinePose(Object *object, int tick, FlightPose *pose)
{
    for (int i = 0; i < turbineCount; i++)
        if (turbines[i] == object) {
            pose->rotation[1] = -TURBINE_HEADING * (360.0 / 4096);
            pose->rotation[2] = -TurbineRoll(i, tick) * (360.0 / 4096);
        }
}

static int CraneRandom(void)
{
    int value;
    do {
        sceneryRandom = (uint32_t)((int32_t)sceneryRandom >> 1) ^ (sceneryRandom << 3);
        value = sceneryRandom & 32767;
    } while (value < 8192);
    return value;
}

static void FindMover(Object **prm, int count, const char *name, GuestMover *mover)
{
    int i;
    Object *object;
    memset(mover, 0, sizeof(*mover));
    for (i = 0; i < count; i++) {
        for (object = prm[i]; object; object = object->next) {
            if (!strcmp(object->name, name)) {
                mover->object = object;
                mover->origin.vx = object->skeleton->relative.t[0];
                mover->origin.vy = object->skeleton->relative.t[1];
                mover->origin.vz = object->skeleton->relative.t[2];
                return;
            }
        }
    }
}

static const struct CartRoute {
    int fromX, fromZ, toX, toZ, travelFrames, restartFrames;
} paths[3] = {
    {3000, -1500, -4000, 2100, 90, 150},
    {-2700, -610, 4600, 1050, 60, 120},
    {-2400, 6000, 1600, -5000, 150, 240}
};

static void CartPose(Object *object, int frame, FlightPose *pose)
{
    for (int i = 0; i < 3; i++) {
        GuestMover *m = &carts[i];
        if (m->object != object) continue;
        const struct CartRoute *route = &paths[i];
        int step = frame % route->restartFrames;
        if (step > route->travelFrames) step = route->travelFrames;
        pose->position[0] = m->origin.vx + 2 * (route->fromX + step * (route->toX - route->fromX) / route->travelFrames);
        pose->position[1] = m->origin.vy - 300; /* (the game lifts them 150 of its units) */
        pose->position[2] = m->origin.vz + 2 * (route->fromZ + step * (route->toZ - route->fromZ) / route->travelFrames);
    }
}

static void CranePose(Object *object, int frame, FlightPose *pose)
{
    for (int i = 0; i < 2; i++) {
        GuestMover *m = &claws[i];
        if (m->object != object) continue;
        int duration, half, start[3], end[3], point[3], axis;
        duration = (i ? 150 : 120) * m->random / 32767;
        half = duration / 2;
        start[0] = i ? 2000 : -3000; start[1] = 240; start[2] = i ? 20 : -80;
        end[0] = start[0] + (i ? -5000 : 5000) * m->random / 32767;
        end[1] = start[1] + (i ? 0 : 30 * m->random / 32767);
        end[2] = start[2] + (i ? -80 : 80) * m->random / 32767;
        if (frame > duration) frame = duration;
        for (axis = 0; axis < 3; axis++) {
            point[axis] = frame <= half ? start[axis] + frame * (end[axis] - start[axis]) / half
                : end[axis] + (frame - half) * (start[axis] - end[axis]) / half;
        }
        pose->position[0] = m->origin.vx + point[0] * 2;
        pose->position[1] = m->origin.vy + point[1] * 2;
        pose->position[2] = m->origin.vz + point[2] * 2;
    }
}

static void MoveGuestScenery(int tick)
{
    FlightPose p = {0};
    int i;
    for (i = 0; i < rotorCount; i++) SetSkeletonDirection(rotors[i]->skeleton, 0, (short)(((tick - 1) * 32) & 4095), 0);
    for (i = 0; i < turbineCount; i++) SetSkeletonDirectionHPR(turbines[i]->skeleton, TURBINE_HEADING, 0, (short)TurbineRoll(i, tick));
    for (i = 0; i < 3; i++) {
        Object *cart = carts[i].object;
        if (!cart) continue;
        CartPose(cart, tick - 1, &p);
        SetSkeletonPosition(cart->skeleton, p.position[0], p.position[1], p.position[2]);
    }
    for (i = 0; i < 2; i++) {
        GuestMover *m = &claws[i];
        if (!m->object) continue;
        int duration = (i ? 150 : 120) * m->random / 32767;
        if (m->phase <= duration) {
            CranePose(m->object, m->phase, &p);
            SetSkeletonPosition(m->object->skeleton, p.position[0], p.position[1], p.position[2]);
        }
        if (++m->phase > duration + 30) {
            m->phase = 0;
            m->random = CraneRandom();
        }
    }
}

/* Qoron IV's vents throw up sparks, five a frame from any of them. They have a table and numbers of their own, so
   that the race's are left alone. */
#define MAX_VENTS 64
static Object *vents[MAX_VENTS];
static int ventCount, sparkSeed = 0x2468ace, sparkSlot;
static SParticle sparks[PARTICLE_COUNT];

void Port64Sparks(int advance)
{
    if (!ventCount || !PortOriginalTrackIs64()) return;
    if (advance) {
        int seed = attractShip, slot = snowCount;
        attractShip = sparkSeed;
        snowCount = sparkSlot;
        for (int i = 0; i < 5; i++) {
            const int *at = vents[newRand() % ventCount]->skeleton->relative.t;
            VECTOR from = {at[0], at[1], at[2], 0};
            AddPitParticles(sparks, 1, &from, 100);
        }
        sparkSeed = attractShip;
        sparkSlot = snowCount;
        attractShip = seed;
        snowCount = slot;
    }
    AsmDrawParticles(sparks, cameraPtr->camPos, !advance);
}

/* Most of Qoron IV runs through caves, where Wipeout 64 draws no sky. The sections are by the way the ship faces.
   (It also skips the sky in some tunnels of other tracks, where that only saves drawing. Those keep theirs.) */
static const struct { short from, to, forward; } caves64[] = {
    {0, 153, 1}, {202, 457, 1}, {0, 159, 0}, {219, 457, 0}};

/* In Qoron IV's caves a dark teal glow fades down to black in the sky's place. */
static Object caveSky;
static SVECTOR caveCorners[3 * 12];
static G4 caveBands[2 * 12];

static void MakeCaveSky(Object *sky)
{
    static const int heights[3] = {-600, -208, 36};
    static const CVECTOR glow = {0, 60, 51, 0}, black = {0, 0, 0, 0};
    for (int r = 0; r < 3; r++)
        for (int c = 0; c < 12; c++) {
            double a = c * 2 * M_PI / 12;
            caveCorners[r * 12 + c] = (SVECTOR){(short)lround(sin(a) * 2560), (short)(heights[r] * 16),
                                                (short)lround(cos(a) * 2560), 0};
            if (r < 2) {
                short at = (short)(r * 12 + c), next = (short)(r * 12 + (c + 1) % 12);
                caveBands[at] = (G4){TypeG4, 0, {at, next, (short)(at + 12), (short)(next + 12)},
                                     {glow, glow, r ? black : glow, r ? black : glow}};
            }
        }
    caveSky = *sky;
    caveSky.vertices = caveCorners;
    caveSky.vertexCount = 3 * 12;
    caveSky.primitives = (Primitive *)caveBands;
    caveSky.primitiveCount = 2 * 12;
    caveSky.extent = 12000;
}

Object *Port64Sky(Object *sky, int section, int forward)
{
    if (!caveSky.vertices || PortOriginal64Index() != 1) return sky;
    for (unsigned i = 0; i < sizeof(caves64) / sizeof(caves64[0]); i++)
        if (caves64[i].forward == !!forward && section >= caves64[i].from && section <= caves64[i].to) return &caveSky;
    return sky;
}

/* Near the road the viewer's camera sees the sky a ship there would. */
Object *Port64ViewSky(Object *sky, TrackCamera *camera)
{
    if (!caveSky.vertices) return sky;
    const TrackSection *s = camera->section, *next = s->nextSection.ptr;
    const int *eye = camera->camPos->relative.t; /* (negated) */
    double heading = camera->hdg * (2 * M_PI / 4096);
    double x = s->centre.vx + eye[0], y = s->centre.vy + eye[1], z = s->centre.vz + eye[2];
    if (x * x + y * y + z * z > 6000.0 * 6000.0) return sky;
    return Port64Sky(sky, s->secNo, sin(heading) * (next->centre.vx - s->centre.vx) +
                                    cos(heading) * (next->centre.vz - s->centre.vz) >= 0);
}

/* On three tracks the rescue droid leaves the grid another way, clear of the scenery. */
int Port64DroidTurn(int *climb)
{
    int course = PortOriginal64Index();
    if (course == 4) {
        *climb = -200;
        return 0;
    }
    return course == 2 || course == 3 ? 8 : -8;
}

/* Dyroness's turbines are the last models of its scenery (platform/original.c). Four of its own are "turbot...". */
static void CollectTurbines(Object *scene)
{
    Object *object;
    int count = 0;
    for (object = scene; object; object = object->next) count++;
    for (object = scene; object; object = object->next, count--)
        if (count <= MAX_TURBINES && !strncmp(object->name, "turb", 4) && strncmp(object->name, "turbot", 6))
            turbines[turbineCount++] = object;
}

/* Wipeout 64's start lights: two housings over the grid, 13 and 22 sections behind the line, each with a radar that
   sweeps once every twelve ticks and turns from red to green with the count. The model's first polygon is the
   screen; the 16th and 19th of the housing, under its wings, are lamps that pulse red. */
#define LIGHT_STAGE 33 /* ticks of each of the count's stages */
static Object lights64[2];
static Skeleton lightPoses[2];
static int lightCount64, lightTick, lightStage, lightFrame;
static void PlaceLights64(Object *model);

static void LightLamps64(Object *object, int tick)
{
    /* (the game steps its phase 140 for each of the two lights, which share their colours) */
    int red = (rsin((tick * 280) & 4095) >> 5) + 128;
    Poly p = {.prim = object->primitives};

    for (int i = 0; i < (u_short)object->primitiveCount; i++) {
        int quad = p.prim->type == TypeGT4;
        for (int k = 0; quad && (i == 16 || i == 19) && k < 4; k++) {
            p.gt4->colour[k].r = (u_char)(red > 255 ? 255 : red);
            p.gt4->colour[k].g = p.gt4->colour[k].b = 40;
        }
        p.ptr += quad ? sizeof(GT4) : sizeof(GT3);
    }
}

static void LightFrame64(Object *object, int tick)
{
    if (!object) {
        PortOriginalLight(lightStage, lightFrame);
        return;
    }
    PortOriginalLight(tick / LIGHT_STAGE < 4 ? tick / LIGHT_STAGE : 3, tick);
    LightLamps64(object, tick);
}

static Object *guestScene;
static TrackSection *boardSections[8];
static int boardHeights[8], boardTops[8], boardBottoms[8], boardScales[8], boardCount;

int PortOriginalLooks(void)
{
    return PortOriginalTrack() >= 0 && !PortOriginalTrackIs64() && !PortOriginalTrackIsNew() && !PortOriginalTrackIsXl();
}

int PortOriginalEightShips(void)
{
    return PortOriginalLooks() && gameType == 2 && raceType != 1;
}

/* A Wipeout 64 track drawn as that game draws it (platform/n64look.h, platform/original.c). */
#define MATERIALS 4096

/* The track's surface textures, just loaded from `first` on. */
void Port64Library(int first, int end)
{
    PortN64Materials(PortOriginalTrackIs64());
    PortN64Scene(PortOriginalTrackIs64());
    if (!PortOriginalTrackIs64()) return;
    for (int i = first; i < end; i++) textureTable[i]->tsb |= N64_PAGE_SHADE;
}

void Port64Scene(Object *object)
{
    /* A material serves every polygon alike on one texture, so it is that texture's alone. */
    static short given[MATERIALS];

    if (!PortOriginalTrackIs64()) return;
    memset(given, 0xFF, sizeof(given));
    for (; object; object = object->next) {
        Poly p = {.prim = object->primitives};
        for (int i = 0; i < (u_short)object->primitiveCount; i++) {
            int type = p.prim->type, size = PortPrimitiveSize(type);
            if (!size) break;
            if ((type == TypeFT3 || type == TypeGT3 || type == TypeFT4 || type == TypeGT4) && (p.f3->flag & N64_PRIM)) {
                int quad = type == TypeFT4 || type == TypeGT4;
                /* (GT3 and GT4 begin as FT3 and FT4 do) */
                short *tsb = quad ? &p.ft4->tsb : &p.ft3->tsb, *pad = quad ? &p.ft4->pad1 : &p.ft3->pad1;
                Texture *t = textureTable[quad ? p.ft4->texture : p.ft3->texture];
                u_char *uv = (u_char *)(quad ? &p.ft4->u0 : &p.ft3->u0);
                int number = ((u_char *)pad)[0] << 8 | ((u_char *)pad)[1]; /* (left big-endian) */
                N64Material m;

                *tsb |= N64_PAGE_SHADE;
                if ((p.f3->flag & N64_PRIM_MATERIAL) && number < MATERIALS && PortOriginalMaterial(number, &m)) {
                    if (given[number] < 0) {
                        m.x = t->u0 & 255;
                        m.y = t->v0 & 255;
                        given[number] = (short)PortN64Material(&m);
                    }
                    if (given[number] >= 0) {
                        for (int k = 0; k < (quad ? 4 : 3); k++) {
                            uv[2 * k] -= t->u0;
                            uv[2 * k + 1] -= t->v0;
                        }
                        *tsb |= N64_PAGE_MATERIAL;
                        *pad = given[number];
                    }
                }
            }
            p.ptr += size;
        }
    }
}

/* Wipeout 64's sky is made about the eye (platform/original.c). */
void PortOriginalPlaceSky(Object *sky)
{
    if (PortOriginalTrackIs64()) SetSkeletonPosition(sky->skeleton, 0, 0, 0);
}

static void Collect(Object **prm, short prmCount, const char *name, Object **found, int *count, int max)
{
    Object *obj;
    int     i;

    *count = 0;
    for (i = 0; i < prmCount; i++) {
        for (obj = prm[i]; obj; obj = obj->next) {
            if (!strncmp(obj->name, name, strlen(name)) && *count < max) {
                found[(*count)++] = obj;
            }
        }
    }
}

/* A race begins: its scenery's moving parts (none but on the original's tracks: XL's own start gantries are
   left as they are). */
void PortOriginalSceneInit(Object **prm, short prmCount, Object *sky)
{
    int looks = PortOriginalLooks();

    PortNewSceneInit(prm, prmCount);
    guestScene = prmCount ? prm[0] : NULL;
    boardCount = 0;
    InitStartBoom(prm, looks ? prmCount : 0);
    ResetStartBoom();
    Collect(prm, looks ? prmCount : 0, "redl", beacons, &beaconCount, MAX_BEACONS);
    /* The original selects the last red-light model, not every tower in the scene. */
    if (beaconCount) {
        beacons[0] = beacons[beaconCount - 1];
        beaconCount = 1;
    }
    Collect(prm, looks ? prmCount : 0, "donkey", pumps, &pumpCount, MAX_PUMPS);
    auroraSky = sky;
    auroraCount = 0;
    if (looks && sky && PortOriginalTrackClass(PortOriginalTrack()) == 2 &&
        !strcmp(PortOriginalTrackModel(PortOriginalTrack()), "silverstream")) InitGuestAurora(sky);
    sceneryFrame = 0;
    rotorCount = turbineCount = ventCount = 0;
    lightCount64 = lightTick = lightStage = lightFrame = 0;
    caveSky.vertices = NULL;
    memset(carts, 0, sizeof(carts)); memset(claws, 0, sizeof(claws));
    memset(signParts, 0, sizeof(signParts));
    if (PortOriginalTrackIs64()) {
        Object *object;
        int i, base = TextureTableCount;
        sceneryRandom = 0x12345678;
        Collect(prm, prmCount, "rot", rotors, &rotorCount, 3);
        if (PortOriginal64Index() == 3) CollectTurbines(guestScene);
        if (PortOriginal64Index() == 1) {
            Collect(prm, prmCount, "fart", vents, &ventCount, MAX_VENTS);
            ClearParticleTable(sparks);
            MakeCaveSky(sky);
        }
        for (i = 0; i < turbineCount; i++) SetSkeletonDirectionHPR(turbines[i]->skeleton, TURBINE_HEADING, 0, 0);
        FindMover(prm, prmCount, "C_CART_1", &carts[0]);
        FindMover(prm, prmCount, "C_CART_2", &carts[1]);
        FindMover(prm, prmCount, "M_CART_4", &carts[2]);
        FindMover(prm, prmCount, "claw1", &claws[0]);
        FindMover(prm, prmCount, "claw2", &claws[1]);
        for (i = 0; i < 2; i++) if (claws[i].object) claws[i].random = CraneRandom();
        LoadCmpFiles(LoadCompressedTextureSequence("\\w64sign.cmp"));
        object = LoadPrm("\\w64sign.prm", (short)base);
        Port64Scene(object);
        for (i = 0; object && i < SIGN_COUNT; i++, object = object->next) {
            signParts[i] = object;
            object->skeleton->super = cameraPtr->camPos;
        }
        if (object) PlaceLights64(object);
    }
}

extern short startBoomCount;
extern Object *startBoomObjs[];

static void GantryFrame(Object *object, int tick)
{
    if (!object) return;
    GT4 *faces = (GT4 *)object->primitives;
    for (int i = 0; i < 3; i++) {
        for (int j = 0; j < 4; j++) {
            CVECTOR *c = &faces[i].colour[j];
            if (tick < (i+1)*33) c->r = c->g = c->b = 40;
            else {
                c->r = i == 2 ? 0 : 255;
                c->g = i == 0 ? 0 : i == 1 ? 128 : 255;
                c->b = 0;
            }
        }
    }
}

void PortOriginalFlightEffects(Object *sky)
{
    int i;
    if (PortOriginalLooks()) {
        for (i = 0; i < pumpCount; i++)
            PortFlightEffect(pumps[i], (FlightEffect){"Pump", 4096.0/20, 0, PumpPose});
        for (i = 0; i < beaconCount; i++)
            PortFlightEffect(beacons[i], (FlightEffect){"Beacon", 4096.0/140, 0, NULL, BeaconFrame});
        for (i = 0; i < startBoomCount; i++)
            PortFlightEffect(startBoomObjs[i], (FlightEffect){"Start lights", 132, 33, NULL, GantryFrame});
        if (auroraCount) PortFlightEffect(sky, (FlightEffect){"Aurora", 4096, 0, NULL, AuroraFrame});
    }
    if (!PortOriginalTrackIs64()) return;
    for (i = 0; i < rotorCount; i++)
        PortFlightEffect(rotors[i], (FlightEffect){"Rotor", 128, 0, RotorPose});
    for (i = 0; i < turbineCount; i++)
        PortFlightEffect(turbines[i], (FlightEffect){"Turbine", 4096.0 / TURBINE_SPEED, 0, TurbinePose});
    for (i = 0; i < 3; i++)
        PortFlightEffect(carts[i].object, (FlightEffect){"Cart", paths[i].restartFrames, 0, CartPose});
    for (i = 0; i < 2; i++)
        PortFlightEffect(claws[i].object, (FlightEffect){"Crane", (i ? 150 : 120) * claws[i].random / 32767 + 30, 0, CranePose});
    for (i = 0; i < lightCount64; i++)
        PortFlightEffect(&lights64[i], (FlightEffect){"Start lights", 4 * LIGHT_STAGE, LIGHT_STAGE, NULL, LightFrame64});
    for (i = 0; i < SIGN_COUNT; i++) {
        if (i != SIGN_HOUSING && i != SIGN_FRAME && i != SIGN_CLOSED)
            PortFlightEffect(signParts[i], (FlightEffect){"Signal pulse", 20, 10, NULL, SignFrame64});
    }
    int x, y, ticks, stride;
    const char *label;
    for (i = 0; PortOriginalSequence(i, &x, &y, &ticks, &stride, &label); i++)
        PortFlightPalette(x, y, (FlightEffect){label, ticks, stride, NULL, TextureFrame64});
}

/* The count before the start (GeneralStartProcs): the gantries' lamps. */
void PortOriginalCount(int updateCount)
{
    if (!PortOriginalLooks()) {
        return;
    }
    if (updateCount == REGION(0x42, 83)) {
        ColourStartBoom(1);
    } else if (updateCount == REGION(0x21, 41)) {
        ColourStartBoom(2);
    } else if (updateCount == 0) {
        ColourStartBoom(3);
    }
}

/* Guest scenery advances at its original 30 Hz, including when the host race is PAL. */
void PortOriginalSceneUpdate(int paused)
{
    if (!paused) {
        int previous = sceneryFrame * 30 / (portPal ? 25 : 30), tick;
        sceneryFrame++;
        for (tick = previous + 1; tick <= sceneryFrame * 30 / (portPal ? 25 : 30); tick++) {
            if (PortOriginalTrackIsNew()) {
                PortNewSceneUpdate(tick);
            } else if (PortOriginalTrackIs64()) {
                MoveGuestScenery(tick);
                PortOriginalAnimate(tick);
            } else if (PortOriginalLooks()) {
                MoveOriginalScenery(tick);
            }
        }
    }
}

/* Height below an overhead polygon. The winding test rejects walls and roofs beside the
   checkpoint; y grows downward, so the board's top must have a larger y than the roof. */
static int BoardBelowRoof(int y, int top, TrackSection *section, VECTOR *points, int count)
{
    int ceiling = (-0x7fffffff - 1), positive = 0, negative = 0, j;
    int64_t area = 0;

    for (j = 0; j < count; j++) {
        VECTOR *v = &points[j], *next = &points[(j + 1) % count];
        int64_t side = (int64_t)(next->vx - v->vx) * (section->centre.vz - v->vz) -
                       (int64_t)(next->vz - v->vz) * (section->centre.vx - v->vx);

        positive |= side > 0;
        negative |= side < 0;
        area += (int64_t)v->vx * next->vz - (int64_t)next->vx * v->vz;
        if (v->vy > ceiling) ceiling = v->vy;
    }
    if (area && !(positive && negative) && ceiling < section->centre.vy - 512 && y + top < ceiling + 128) {
        y = ceiling + 128 - top;
    }
    return y;
}

/* XL's board height can intersect a guest's tunnel. Wipeout 64's roofs are scenery,
   rather than track faces. Test their polygons once per board and keep its height for the race. */
static void ScaleBoard(Object *shape, int scale)
{
    int row, col;
    /* DrawDroid resets the rotation before each call, so the scale cannot accumulate. */
    for (row = 0; row < 3; row++) {
        for (col = 0; col < 3; col++) {
            shape->skeleton->relative.m[row][col] =
                (short)((shape->skeleton->relative.m[row][col] * scale) / 4096);
        }
    }
}

static int FitDroid(Object *shape, TrackSection *section, int offset)
{
    Object *object;
    int y = section->centre.vy - offset, top = 0, bottom = 0, scale = 4096, i, j;

    if (!PortOriginalTrackIs64()) return y;
    for (i = 0; i < (u_short)shape->vertexCount; i++) {
        if (shape->vertices[i].vy < top) top = shape->vertices[i].vy;
        if (shape->vertices[i].vy > bottom) bottom = shape->vertices[i].vy;
    }
    for (i = 0; i < boardCount; i++) {
        if (boardSections[i] == section && boardTops[i] == top && boardBottoms[i] == bottom) {
            ScaleBoard(shape, boardScales[i]);
            return boardHeights[i];
        }
    }
    for (object = guestScene; object; object = object->next) {
        Poly poly;
        poly.prim = object->primitives;
        for (i = 0; i < (u_short)object->primitiveCount; i++) {
            const short *coords;
            int count, size;
            VECTOR points[4];
            MATRIX *m = &object->skeleton->relative;

            switch (poly.prim->type) {
            case TypeF3: coords = poly.f3->coords; count = 3; size = sizeof(F3); break;
            case TypeFT3: coords = poly.ft3->coords; count = 3; size = sizeof(FT3); break;
            case TypeG3: coords = poly.g3->coords; count = 3; size = sizeof(G3); break;
            case TypeGT3: coords = poly.gt3->coords; count = 3; size = sizeof(GT3); break;
            case TypeF4: coords = poly.f4->coords; count = 4; size = sizeof(F4); break;
            case TypeFT4: coords = poly.ft4->coords; count = 4; size = sizeof(FT4); break;
            case TypeG4: coords = poly.g4->coords; count = 4; size = sizeof(G4); break;
            case TypeGT4: coords = poly.gt4->coords; count = 4; size = sizeof(GT4); break;
            case TypeTSPR: case TypeBSPR: poly.ptr += sizeof(SPR); continue;
            default: size = count = 0; coords = NULL; break;
            }
            if (!size) break;
            for (j = 0; j < count; j++) {
                /* The quad's file order is a triangle strip, not a perimeter. */
                int corner = count == 4 && j >= 2 ? 5 - j : j;
                const SVECTOR *v = &object->vertices[coords[corner]];
                points[j].vx = ((m->m[0][0]*v->vx + m->m[0][1]*v->vy + m->m[0][2]*v->vz) >> 12) + m->t[0];
                points[j].vy = ((m->m[1][0]*v->vx + m->m[1][1]*v->vy + m->m[1][2]*v->vz) >> 12) + m->t[1];
                points[j].vz = ((m->m[2][0]*v->vx + m->m[2][1]*v->vy + m->m[2][2]*v->vz) >> 12) + m->t[2];
            }
            y = BoardBelowRoof(y, top, section, points, count);
            poly.ptr += size;
        }
    }
    /* A marker can be taller than a guest tunnel. Keep its proportions while
       fitting both edges between the roof clearance and the racing surface. */
    if (y + bottom > section->centre.vy - 512 && bottom > top) {
        int roof = y + top, floor = section->centre.vy - 512;
        if (floor > roof) {
            scale = (floor - roof) * 4096 / (bottom - top);
            y = roof - top * scale / 4096;
        }
    }
    ScaleBoard(shape, scale);
    if (boardCount < 8) {
        boardSections[boardCount] = section;
        boardTops[boardCount] = top;
        boardBottoms[boardCount] = bottom;
        boardScales[boardCount] = scale;
        boardHeights[boardCount++] = y;
    }
    return y;
}

int PortOriginalFitDroid(Object *shape, TrackSection *section)
{
    return FitDroid(shape, section, 3000);
}

/* N64 atan2 rounds the 12-bit ratio before its 16-bit angle lookup, then
   shifts the signed angle down by four. PS1 ratan2 uses a different table. */
static int SignAngle64(int x, int z)
{
    unsigned ax = x < 0 ? 0u - (unsigned)x : (unsigned)x;
    unsigned az = z < 0 ? 0u - (unsigned)z : (unsigned)z;
    unsigned small = ax < az ? ax : az, large = ax > az ? ax : az;
    unsigned numerator, index, bits = 0, value;
    int angle;
    if (!large) return 0;
    for (value = small; value; value >>= 1) bits++;
    if (bits > 20) {
        large >>= bits - 20;
        numerator = small << (32 - bits);
    } else {
        numerator = small << 12;
    }
    index = numerator / large;
    if ((numerator % large) * 2u > large) index++;
    /* Reconstruct the lookup value without a second copy of the ROM table. */
    angle = (int)(atan(index / 4096.0) * (65536.0 / 6.2831853071795864769) + 0.5);
    if (ax > az) angle = 16384 - angle;
    if (z < 0) angle = 32768 - angle;
    if (x < 0) angle = -angle;
    return (short)angle >> 4;
}

static void SignDirection64(Skeleton *skeleton, int heading)
{
    double radians = (heading & 4095) * (6.2831853071795864769 / 4096.0);
    int sine = (int)lround(sin(radians) * 16384.0);
    int cosine = (int)lround(cos(radians) * 16384.0);
    MATRIX *m = &skeleton->relative;
    memset(m->m, 0, sizeof(m->m));
    /* The N64 multiplies 14-bit trig values before reducing to 12 bits.
       Negating after the shift loses a unit for some headings. */
    m->m[0][0] = m->m[2][2] = (short)(cosine >> 2);
    m->m[0][2] = (short)((-sine) >> 2);
    m->m[2][0] = (short)(sine >> 2);
    m->m[1][1] = 4096;
    skeleton->update = 1;
}

/* The N64 uses the pit/sign housing and its own S, F, C and arrow faces, rather than XL's droid. */
int PortOriginalDrawDroid(TrackSection *section, int texture, int mirrored, int tick)
{
    Object *body = signParts[SIGN_HOUSING], *panel;
    TrackSection *position;
    MATRIX *m;
    FT4 *face;
    /* N64 vertex intensity 255 is unmodulated; the PS1's equivalent is 128. */
    int heading, colour = tick % 20 < 10 ? 128 : 64;
    if (!PortOriginalTrackIs64() || !body) return 0;
    if (texture == 3 && KNOWN64(PortOriginal64Index())) mirrored = !pitSigns64[PortOriginal64Index()].left;
    panel = signParts[texture == 0 ? SIGN_START : texture == 1 ? SIGN_FINISH :
                      texture == 2 ? SIGN_CHECKPOINT : mirrored ? SIGN_RIGHT : SIGN_LEFT];
    if (!panel) return 0;
    /* The placement routine advances past the flagged checkpoint section.
       Its height is fixed, including in tunnels; it never rescales the housing. */
    position = section->nextSection.ptr;
    heading = 4096 - SignAngle64(position->centre.vx - position->prevSection.ptr->centre.vx,
                                position->centre.vz - position->prevSection.ptr->centre.vz);
    SignDirection64(body->skeleton, heading);
    SetSkeletonPosition(body->skeleton, (position->centre.vx >> 1) * 2,
                        ((position->centre.vy - 2500) >> 1) * 2, (position->centre.vz >> 1) * 2);
    /* The original composes the panel's -600 offset in half-size coordinates.
       Compose here before doubling to preserve that rounding in native units. */
    m = &body->skeleton->relative;
    panel->skeleton->super = body->skeleton->super;
    panel->skeleton->relative = *m;
    SetSkeletonPosition(panel->skeleton, m->t[0] + ((m->m[0][2] * -600) >> 12) * 2,
                        m->t[1] + ((m->m[1][2] * -600) >> 12) * 2,
                        m->t[2] + ((m->m[2][2] * -600) >> 12) * 2);
    face = (FT4 *)panel->primitives;
    face->colour.r = face->colour.g = face->colour.b = (u_char)colour;
    /* One stable drawing identity per gate, including the far pass. */
    PortInterpInstance(section->secNo);
    AsmDrawObject(body, cameraPtr->camPos, 0);
    PortInterpInstance(section->secNo);
    PortFarObject(body);
    PortInterpInstance(section->secNo);
    AsmDrawObject(panel, cameraPtr->camPos, 0);
    PortInterpInstance(section->secNo);
    PortFarObject(panel);
    PortInterpInstance(-1);
    return 1;
}

static void PlaceLights64(Object *model)
{
    TrackSection *section = NULL;
    for (int i = 0; i < track->sectionCount && !section; i++)
        if (track->sections[i].secNo == startLinePos[HOST_FOLDER]) section = &track->sections[i];
    if (!section) return;
    for (int back = 1; lightCount64 < 2; back++) {
        section = section->prevSection.ptr;
        if (back != 13 && back != 22) continue;
        TrackSection *before = section->prevSection.ptr;
        Object *light = &lights64[lightCount64];
        Skeleton *pose = &lightPoses[lightCount64++];
        *light = *model;
        *pose = *model->skeleton;
        light->next = NULL;
        light->skeleton = pose;
        pose->super = cameraPtr->camPos;
        SignDirection64(pose, 4096 - SignAngle64(section->centre.vx - before->centre.vx,
                                                 section->centre.vz - before->centre.vz));
        SetSkeletonPosition(pose, section->centre.vx, section->centre.vy - 2000, section->centre.vz);
    }
}

/* The start lights at `countdown` of the race's count (the thresholds are XL's own). */
int Port64Lights(int countdown, int advance)
{
    if (!lightCount64 || !PortOriginalTrackIs64()) return 0;
    if (advance) {
        lightStage = countdown >= REGION(67, 84) ? 0 : countdown >= REGION(34, 42) ? 1 : countdown > 0 ? 2 : 3;
        lightFrame = lightTick++;
        LightLamps64(&lights64[0], lightTick);
    }
    PortOriginalLight(lightStage, lightFrame);
    for (int i = 0; i < lightCount64; i++) {
        lights64[i].skeleton->update = 1;
        AsmDrawObject(&lights64[i], cameraPtr->camPos, 0);
        PortFarObject(&lights64[i]);
    }
    return 1;
}

/* Qirex's XL Rapier profile outruns the original circuits' ramps. Use its
   original Rapier profile when racing those circuits with the original model. */
void PortOriginalShipPhysics(ShipData *ship, int number, int shipClass)
{
    if (PortOriginalLooks() && number >= 6 && number < 9 && shipClass == 2) {
        ship->mass = 150;
        ship->maxThrust = 1400;
        ship->resistance = 130;
        ship->skid = 16;
        ship->headingInc = PAL_SPEED(140);
        ship->maxHeading = PAL_SPEED(1920);
    }
}
