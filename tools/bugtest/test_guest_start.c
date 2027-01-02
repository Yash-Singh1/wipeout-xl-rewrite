/* Wipeout 64's start lights, pit arrows, sparks, cave sky and turbines. No disc required. */
#include "../../game/src/portorig.c"
#include <assert.h>
#include <string.h>
int portPal;
static int course = 5;
int PortOriginalTrackIs64(void) { return course >= 0; }
int PortOriginal64Index(void) { return course; }
static Skeleton camera;
static TrackCamera view = {&camera};
TrackCamera *cameraPtr = &view;
short startLinePos[2] = {0, 59};
TrackData *track;
int attractShip = 77, snowCount = 9;
static int drawCount, stage = -1, frame = -1, emitted, held;
int rsin(int angle) { return angle & 4095; }
void SetSkeletonPosition(Skeleton *s, int x, int y, int z)
{ s->relative.t[0] = x; s->relative.t[1] = y; s->relative.t[2] = z; s->update = 1; }
void AsmDrawObject(Object *o, Skeleton *cam, int roll) { (void)o; (void)cam; (void)roll; drawCount++; }
void PortFarObject(Object *o) { (void)o; }
void PortInterpInstance(int instance) { (void)instance; }
void PortOriginalLight(int s, int f) { stage = s; frame = f; }
int newRand(void) { return ++attractShip; }
void AddPitParticles(SParticle *particles, int count, VECTOR *pos, int fallSpeed)
{ assert(particles == sparks && count == 1 && pos->vx == 500 && fallSpeed == 100); snowCount++; emitted++; }
void AsmDrawParticles(SParticle *particles, Skeleton *cam, int mode)
{ assert(particles == sparks && cam == &camera); held = mode; }

int main(void)
{
    static TrackSection road[100];
    TrackData data = {0};
    Object model = {0};
    Skeleton pose = {0};
    GT4 faces[22] = {0};

    for (int i = 0; i < 100; i++) {
        road[i].secNo = (short)i;
        road[i].centre.vz = i * 1000;
        road[i].nextSection.ptr = &road[(i + 1) % 100];
        road[i].prevSection.ptr = &road[(i + 99) % 100];
    }
    data.sections = road; data.sectionCount = 100; track = &data;
    for (int i = 0; i < 22; i++) faces[i].type = TypeGT4;
    model.skeleton = &pose; model.primitives = (Primitive *)faces; model.primitiveCount = 22;

    assert(!Port64Lights(100, 1) && !drawCount);
    PlaceLights64(&model);
    assert(lightCount64 == 2);
    assert(lightPoses[0].relative.t[2] == 46000 && lightPoses[1].relative.t[2] == 37000);
    assert(lightPoses[0].relative.t[1] == -2000 && lightPoses[0].super == &camera);

    static const int counts[][2] = {{150, 0}, {67, 0}, {66, 1}, {34, 1}, {33, 2}, {1, 2}, {0, 3}};
    for (int i = 0; i < 7; i++) {
        drawCount = 0;
        assert(Port64Lights(counts[i][0], 1) && drawCount == 2);
        assert(stage == counts[i][1] && frame == i);
    }
    assert(Port64Lights(100, 0) && stage == 3 && frame == 6); /* paused */
    for (int i = 0; i < 22; i++) assert(faces[i].colour[0].g == (i == 16 || i == 19 ? 40 : 0));
    LightFrame64(&model, 40);
    assert(stage == 1 && frame == 40);
    LightFrame64(NULL, 0);
    assert(stage == 3 && frame == 6);
    portPal = 1;
    Port64Lights(84, 1); assert(stage == 0);
    Port64Lights(83, 1); assert(stage == 1);
    portPal = 0;

    /* The arrow's side is the track's own. */
    FT4 panels[SIGN_COUNT] = {0};
    Object parts[SIGN_COUNT] = {0};
    Skeleton poses[SIGN_COUNT] = {0};
    for (int i = 0; i < SIGN_COUNT; i++) {
        parts[i].skeleton = &poses[i]; parts[i].primitives = (Primitive *)&panels[i]; signParts[i] = &parts[i];
    }
    PortOriginalDrawDroid(&road[6], 3, 1, 0);
    assert(panels[SIGN_LEFT].colour.r == 128 && !panels[SIGN_RIGHT].colour.r);
    course = 0;
    PortOriginalDrawDroid(&road[6], 3, 0, 0);
    assert(panels[SIGN_RIGHT].colour.r == 128);

    int climb = -140;
    assert(Port64DroidTurn(&climb) == -8 && climb == -140);
    course = 2; assert(Port64DroidTurn(&climb) == 8);
    course = 4; assert(Port64DroidTurn(&climb) == 0 && climb == -200);

    /* Sparks leave the race's random numbers and particle slots alone. */
    Port64Sparks(1); assert(!emitted);
    pose.relative.t[0] = 500; vents[0] = &model; ventCount = 1;
    Port64Sparks(1); assert(emitted == 5 && !held && attractShip == 77 && snowCount == 9);
    Port64Sparks(0); assert(emitted == 5 && held);

    Object sky = {0};
    assert(Port64Sky(&sky, 40, 1) == &sky);
    course = 1;
    MakeCaveSky(&sky);
    assert(Port64Sky(&sky, 40, 1) == &caveSky && Port64Sky(&sky, 180, 1) == &sky);
    assert(Port64Sky(&sky, 156, 1) == &sky && Port64Sky(&sky, 156, 0) == &caveSky);
    assert(Port64Sky(&sky, 300, 0) == &caveSky);
    view.section = &road[40];
    SetSkeletonPosition(&camera, 0, 1000, -40000);
    assert(Port64ViewSky(&sky, &view) == &caveSky);
    SetSkeletonPosition(&camera, 0, 20000, -40000);
    assert(Port64ViewSky(&sky, &view) == &sky);

    static Object scene[16];
    for (int i = 0; i < 16; i++) {
        strcpy(scene[i].name, i < 3 ? "turbot1_1" : "turbr1");
        scene[i].next = i < 15 ? &scene[i + 1] : NULL;
    }
    CollectTurbines(scene);
    assert(turbineCount == 13 && turbines[0] == &scene[3]);

    course = -1;
    assert(!Port64Lights(100, 1) && Port64Sky(&sky, 40, 1) == &sky);
    puts("N64 start lights, pit arrows, sparks, cave sky and turbines: OK");
    return 0;
}
