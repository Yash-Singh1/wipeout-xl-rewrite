/* Port: the debug console's track launcher. A course chosen there (portFlight.load, platform/flight.h) loads at once
   and opens in the track viewer, from the title, the menus or another race. main.c, menus.c, pc/pcmenus.c and
   racectrl.c each leave what they are doing for it. The player's own choices in the menus are put back afterwards,
   and as the launcher offers tracks the player has not unlocked, a race begun from it keeps no records or medals. */
#include "functions.h"
#include "globals.h"
#include "menus.h"
#include "portcourse.h"
#include "portorig.h"
#include "racectrl.h"
#include "../../platform/flight.h"
#include "../../platform/link.h"

#define XL_COURSES  8
#define HOST_TRACK  0 /* a guest takes Talon's Reach's place (portorig.c) */
#define HOST_FOLDER 1

extern s32           raceType;
extern s16           raceFlag;
extern int           ownShip, remoteShip;
extern ConfigData   *gameData;
extern unsigned char raceTracks[];

static struct {
    int  launched, attract, ship, guest;
    char shipClass;
    int  trackNum, actTrackNum;
} before;

/* XL's courses, its unused one when the disc has it, then the guests: the discs', the port's own and the player's,
   which the menus may not offer. */
static int XlCourses(void)
{
    return XL_COURSES + (PortUnusedTrack() >= 0);
}

static int CourseGuest(int course)
{
    return course < XL_COURSES ? -1 : course < XlCourses() ? PortUnusedTrack() : course - XlCourses();
}

int PortFlightCourseCount(void)
{
    return XlCourses() + PortOriginalTrackCount() + PortNewTrackTotal();
}

const char *PortFlightCourseName(int course)
{
    static const char *const names[XL_COURSES] = {"Talon's Reach", "Sagarmatha", "Valparaiso", "Phenitia Park",
                                                  "Gare d'Europa", "Odessa Keys", "Vostok Island", "Spilskinanke"};

    return course < XL_COURSES ? names[course] : PortOriginalTrackName(CourseGuest(course));
}

const char *PortFlightCourseGame(int course)
{
    int index = course - XlCourses();

    return index < 0 ? "Wipeout XL" : index < PortOriginalFoundCount() ? "Wipeout" :
           index < PortOriginalTrackCount() ? "Wipeout 64" : "Custom tracks";
}

/* The class a course is raced at. The original Wipeout's circuits are each two courses, one after the other: the same
   road at Venom and at Rapier, with its own sky and scenery. */
const char *PortFlightCourseClass(int course)
{
    static const char *const classes[] = {"Vector", "Venom", "Rapier", "Phantom"};

    return classes[(course < XL_COURSES ? course / 2 : PortOriginalTrackClass(CourseGuest(course))) & 3];
}

/* The course the menus or the race have now. */
int PortFlightCourse(void)
{
    int guest = PortOriginalTrack();

    if (guest >= 0) {
        return guest == PortUnusedTrack() ? XL_COURSES : XlCourses() + guest;
    }
    return gameData && gameData->trackNum >= 0 && gameData->trackNum < XL_COURSES ? gameData->trackNum : 0;
}

/* (not gameType: at the title there is none yet) */
int PortCourseWanted(void)
{
    return portFlight.load > 0 && !PortLinkRole() && !PortTracing();
}

/* The next race is the course asked for. attract: the demonstration was running (its track is not the player's). */
void PortCourseLaunch(ConfigData *config, int attract)
{
    int course = portFlight.load - 1;

    portFlight.load = 0;
    if (course >= PortFlightCourseCount()) {
        course = 0; /* (a disc taken away meanwhile) */
    }
    before.launched = 1;
    before.attract = attract;
    before.ship = ownShip;
    before.guest = PortOriginalTrack();
    before.shipClass = config->shipClass;
    before.trackNum = config->trackNum;
    before.actTrackNum = config->actTrackNum;
    if (course < XL_COURSES) {
        PortOriginalChoose(-1);
        config->trackNum = course;
        config->actTrackNum = raceTracks[course];
        config->shipClass = course / 2; /* (the class each opens in) */
    } else {
        PortOriginalChoose(CourseGuest(course));
        config->trackNum = HOST_TRACK;
        config->actTrackNum = HOST_FOLDER;
        config->shipClass = PortOriginalTrackClass(CourseGuest(course));
    }
    config->class1Race = config->class2Race = 0;
    continuesLeft = 0;
    raceType = RACE_ARCADE;
    remoteShip = -1;
    portFlight.nextRace = 1;
}

int PortCourseLaunched(void)
{
    return before.launched;
}

/* The race is over: what the player had chosen in the menus again. */
void PortCourseLeft(ConfigData *config)
{
    if (!before.launched) {
        return;
    }
    before.launched = 0;
    ownShip = before.ship;
    PortOriginalChoose(before.guest);
    config->shipClass = before.shipClass;
    config->trackNum = before.trackNum;
    config->actTrackNum = before.actTrackNum;
    if (before.attract) {
        raceFlag = 0; /* the menus put back what they kept before the demonstration */
    }
}
