/* The race steers with the NeGcon settings TWIST CONFIG shows, also after a race (the menus start again), after a
   restart and after a save is loaded; so do the button bindings. Drives the game's own menu, card and steering code. */
#include "../../game/src/control.c"
#include <assert.h>
#include <setjmp.h>
#include "card.h"
#include "ghost.h"
#include "menus.h"
#include "hiscores.h"

extern MenuEntry *menu;
extern int currMenu;
extern u_short keyDefineThrustPad[2], keyDefineFire[2];
void CopyGameData(ConfigData *gameData, MenuSelection *selection, short saveSelection, KeyConfig *keyConfig, HiScoreData *cardState);

int portEuropeCard, portEuropeDisc, portJapanDisc, portPal;
static MenuEntry entries[64];
static ConfigData config;
static MenuSelection selection;
static HiScoreData scores;

/* One save on the card: header, records, settings. */
static u_char file[0x200 + 0x600 + 0x100];
static int at;
int PsyqOpen(char *name, int mode) { at = 0; return 3; }
int PsyqClose(int fd) { return 0; }
int PsyqRead(int fd, void *buffer, int size)
{
    assert(at + size <= (int)sizeof(file));
    memcpy(buffer, file + at, (size_t)size);
    at += size;
    return size;
}
void SetCdVolume(int volume) { }
void SetSoundVolume(int volume) { }
void CdMusicPlay(int number, int mute) { }
int newRand(void) { return 0; }

/* The menus' start, as after every race: as far as the settings go (what follows draws). */
static jmp_buf started;
void InitDynamicMem(HeapBlock *block, int size) { }
void SfxSetReverbDepth(u_char depth) { }
void KillControlledSound(void) { }
void SetSkeletonPosition(Skeleton *skeleton, int x, int y, int z) { longjmp(started, 1); }
static void ReturnToMenus(void)
{
    int state = 0;

    if (!setjmp(started)) {
        MenuControl(&config, NULL, &state, 0);
        assert(0);
    }
}

/* TWIST CONFIG, accepted with these settings. */
static void Choose(int lock, int centre, int dead)
{
    currMenu = MENU_NEGCON_TWIST;
    selection.negconCenter = (u_char)lock;
    selection.negconMin = (u_char)centre;
    selection.negconType = (signed char)dead;
    CopyGameData(&config, &selection, 1, (KeyConfig *)&savedKeyConfig, &scores);
}

/* How far the ship turns for the controller twisted a quarter left, straight, a little and a lot right. */
typedef struct Turns { short turn[4]; } Turns;
static Turns Steer(void)
{
    static const u_char twisted[4] = {64, 128, 144, 200};
    ShipData ship = {0};
    Turns turns;
    int i;

    ship.maxHeading = 2560;
    for (i = 0; i < 4; i++) {
        ControlInput control = {0};

        control.head = 2;
        control.steering = twisted[i];
        turns.turn[i] = SteeringTarget(&ship, &control);
    }
    return turns;
}

static int failures;
static void Same(const char *when, Turns want)
{
    Turns got = Steer();

    if (memcmp(&got, &want, sizeof(got))) {
        printf("%s: turns %d %d %d %d, set as %d %d %d %d\n", when, got.turn[0], got.turn[1], got.turn[2], got.turn[3],
               want.turn[0], want.turn[1], want.turn[2], want.turn[3]);
        failures++;
    }
}

static void Save(void)
{
    u_long block[64] = {0};

    BuildSaveBlock(block, &config);
    memcpy(file + 0x800, block, 0x100);
}

int main(void)
{
    static const int locks[] = {42, 100, 127, 128, 213, 255}; /* (below 128: twisted left) */
    Turns want, other;
    size_t i;

    gameData = tempGameData = &config;
    menu = entries;
    InitGameData(&config);

    /* a race, and the menus again */
    for (i = 0; i < sizeof(locks) / sizeof(locks[0]); i++) {
        char when[40];

        Choose(locks[i], 120, 2);
        want = Steer();
        ReturnToMenus();
        sprintf(when, "after a race, lock %d", locks[i]);
        Same(when, want);
    }

    /* the program starts again: the console's defaults, then the save */
    Choose(42, 150, 3);
    want = Steer();
    savedKeyConfig.pad[0][0] = 0x2000; savedKeyConfig.pad[0][1] = 0x4000;
    savedKeyConfig.pad[1][0] = 0x8FF1; savedKeyConfig.pad[1][1] = 0x8FF0;
    Save();
    config.initMagic = 0;
    InitGameData(&config);
    other = Steer();
    assert(memcmp(&want, &other, sizeof(want)));
    assert(LoadCardInitData("AUTOSAVE", 0, &config));
    Same("save loaded at the start", want);
    ReturnToMenus();
    Same("save loaded at the start, in the menus", want);
    assert(keyDefineThrustPad[0] == 0x2000 && keyDefineFire[0] == 0x4000);
    assert(keyDefineThrustPad[1] == 0x8FF1 && keyDefineFire[1] == 0x8FF0);

    /* another save, from the LOAD/SAVE screen; a ghost steered with other settings is not raced */
    Choose(255, 128, 1);
    keyDefineThrustPad[1] = 0x8FF0;
    replayBuffer->control = 2;
    replayBuffer->disabled = 0;
    ReturnToMenus();
    assert(!replayBuffer->disabled);
    assert(LoadCardData("AUTOSAVE", 0, &config));
    Same("save loaded in the menus", want);
    assert(keyDefineThrustPad[1] == 0x8FF1);
    if (failures) {
        return 1;
    }
    assert(replayBuffer->disabled);
    Choose(255, 128, 1);
    replayBuffer->control = 1; /* (a digital pad's does not depend on them) */
    replayBuffer->disabled = 0;
    assert(LoadCardData("AUTOSAVE", 0, &config));
    assert(!replayBuffer->disabled);
    puts("the race steers with the NeGcon settings shown, after a race, a restart and a load: OK");
    return 0;
}
