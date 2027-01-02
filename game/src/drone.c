#include "functions.h"
#include "weapon.h"
#include "track.h"
#include "racectrl.h"
#include "../../platform/trace.h" /* Port: lockstep test hooks */
#include "include_asm_g8.h"
#include "portcross.h"

extern TrackData *track;
extern short      activeShipCount;
extern ShipRank   shipRank[];

/* A new drone is lifted to its flying height over the start countdown, then starts steering.
   Port: it is called through ShipData.update, so it takes the five arguments of every update function;
   the last two are not read. */
void UpdateDroneShipStart(ShipData *ships, Object **unused, int shipNo, WeaponData *unusedWeapons, ControlInput *unusedControl)
{
    ShipData *ship;
    int       remaining;

    ship = &ships[shipNo];
    ship->prevShipSect = ship->nearTrkSect;
    SectionSearch(ship); /* Port: the console also left track in the unused second argument register */
    if (ship->updateCount == START_COUNTDOWN_FRAMES) {
        ship->startY = ship->ppivot.vy;
    }
    ship->ppivot.vy = ship->startY + (rsin(ship->updateCount * ((shipNo * 3) + 80)) >> 7);
    remaining = ship->updateCount - 1;
    ship->updateCount = remaining;
    if (remaining == 0) {
        ship->update = UpdateDroneShip;
    }
}

extern int       ownShip;
extern int       remoteShip;
extern short     pitLaneSection1[];
extern short     pitLaneSection2[];
extern int       pitLaneDirection[];
extern int       shipDamage[];
extern u_short   classSpeedLimit[];
extern short     classSpeedMargin[];
extern u_short   classAccel[];
extern short     classSteer[];
/* The European program's steering bias per class, in place of classSteer (no rule relates the two). */
static const short classSteerPal[4] = { 1190, 1580, 2070, 2160 };
extern RaceLine  raceLines[];

/* Speed gained on a speed-up pad, per ship class. */
typedef struct ClassBonus {
    short value[4];
} ClassBonus;

extern ClassBonus droneInitVector[];

/* Samples played when a drone fires. */
#define SFX_MINES      20
#define SFX_MISSILE    21
#define SFX_ROCKET     22
#define SFX_SHOCKWAVE  24

/* ShipData.combatAttr: the drone's temperament. */
#define DRONE_STEADY    0x10
#define DRONE_AMBUSHER  0x20
#define DRONE_HUNTER    0x40

#define TRACK_MAGNET 64
#define TARGETHEIGHT 256

/* Steers a computer-controlled ship round the track (or over it when it is flying), lets it
   speed up, fire at the human player and take junctions, then integrates its motion. */
void UpdateDroneShip(ShipData *ships, Object **shipShapes, int shipNo, WeaponData *weaponIndex, ControlInput *control)
{
    VECTOR       offset;
    VECTOR       targetVector;
    VECTOR       facePoint;
    VECTOR       bestPath;
    VECTOR       unused;
    Vector       path1;
    Vector       path2;
    ClassBonus   speedBonus;
    VECTOR       direction;
    short         lateral;
    short         along;
    short         humanMoveDist;
    short         boostStep;
    short         humanNo;
    ShipData     *humanShip;
    TrackSection *section;
    TrackSection *nearSect;
    TrackSection *nextSection;
    short         i;
    short         decide;
    int           zoneWindow;
    int           steerBias;
    short         rivalNo;
    ShipData     *rival;
    int           packDiff;
    int           packGap;
    u_short       attr;
    short         blocked;
    u_char        weapon;
    int           weaponType;
    int           horizontalDistance;
    int           alpha;
    int           magnitude;
    int           speedZ;
    int           numToSpeed;
    short         steer;
    short         startCount;
    short         ahead;
    int           humanRaceGap;
    short         aheadDiff;
    short         aheadGap;
    int           humanSectionGap;
    short         zone;
    u_short       temperament;
    u_short       currentSpeed;
    u_short       raceDistance;
    ShipData     *aheadShip;
    ShipData     *ship;
    Face         *face;
    ShipData     *self;
    int           crossed;

    /* The human ship this drone is measured against: the remote player when it is ahead of the local one
       (in a link race), else the local player. */
    speedBonus = droneInitVector[0];
    blocked = 0;
    offset.vx = 0;
    offset.vy = 0;
    offset.vz = 0;
    /* Port: the console stored the low halfword of ownShip / remoteShip (read with lhu); the conversion to short is the same. */
    if ((gameType != GAME_SINGLE_PLAYER) && (playerPosition >= remoteRacePos)) {
        humanNo = remoteShip;
    } else {
        humanNo = ownShip;
    }
    ship = ships + shipNo;
    startCount = ship->numToSpeed;
    humanShip = ships + humanNo;
    /* Launch acceleration while numToSpeed counts down, afterwards the speed creeps up to its limit. */
    if (startCount > 0) {
        temperament = ship->combatAttr;
        ship->numToSpeed = startCount - 1;
        ship->updateCount = 0;
        if ((temperament & DRONE_STEADY) || (shipNo == ownShip) || (shipNo == remoteShip)) {
            if ((ship->remoteMax + (classSpeedMargin[shipClassIndex] / 2)) >= ship->speed) {
                ship->speed = ship->speed + (ship->remoteMagnitude + classAccel[shipClassIndex]);
            }
        } else if (temperament & DRONE_AMBUSHER) {
            if ((ship->remoteMax + ((classSpeedMargin[shipClassIndex] * 32) / 35)) >= ship->speed) {
                ship->speed = ship->speed + (ship->remoteMagnitude + classAccel[shipClassIndex]);
            }
        } else if (temperament & DRONE_HUNTER) {
            if ((ship->remoteMax + ((classSpeedMargin[shipClassIndex] * 32) / 27)) >= ship->speed) {
                ship->speed = ship->speed + (ship->remoteMagnitude + classAccel[shipClassIndex]);
            }
        }
    } else if (ship->autopilotCount == 0) {
        if (ship->speed <= ship->remoteMax) {
            ship->speed = ship->speed + ship->remoteMagnitude;
        }
    } else {
        if ((ship->remoteMax * 2) >= ship->speed) {
            ship->speed = ship->speed + (ship->remoteMagnitude * 3);
        }
    }
    crossed = PortCross(ship); /* Port: carried over a gap of the dressed unused track */
    if (!crossed && !(ship->attr & FLYING)) {
        /* Steer along the track base face; overtake a ship in front if it is close and slower. */
        face = track->faces + ship->nearTrkSect->faceStart;
        while (!(face->flags & TRACK_BASE)) {
            face++;
        }
        self = ships + shipNo;
        raceDistance = (u_short)raceLines[self->nearSecNo].distance;
        humanRaceGap = raceDistance - (u_short)raceLines[ships[humanNo].nearSecNo].distance;
        humanSectionGap = humanRaceGap;
        if ((short)humanRaceGap < 0) {
            humanSectionGap = numTrackSections + humanRaceGap;
        }
        ahead = getShipInfrontLAP(ships, shipNo);
        if (ahead != -1) {
            aheadShip = ships + ahead;
            aheadDiff = (u_short)raceLines[aheadShip->nearSecNo].distance - raceDistance;
            aheadGap = aheadDiff;
            if (aheadDiff < 0) {
                aheadGap = numTrackSections + aheadDiff;
            }
            aheadGap = PortSectionGap(aheadGap); /* Port */
            if ((aheadGap < 0x20) && (aheadShip->moveDist < self->moveDist)) {
                lookForWayPast(&offset, ships, shipNo, ahead);
            } else {
                followRaceLine(&offset, ships, face, shipNo);
            }
        } else {
            followRaceLine(&offset, ships, face, shipNo);
        }
        /* Zone: how far the drone is ahead of (+) or behind (-) the human ship, in bands of sections; 100 means
           out of range. */
        if (ship->autopilotCount == 0) {
            if (((short)numTrackSections / 2) < (short)humanSectionGap) {
                humanSectionGap -= numTrackSections;
            }
            humanSectionGap = PortSectionGap(humanSectionGap); /* Port */
            zoneWindow = humanSectionGap + 79;
            zone = 100;
            if ((u_short)zoneWindow < 163) {
                if ((u_short)(humanSectionGap - 41) < 40) {
                    zone = 3;
                }
                if ((u_short)(humanSectionGap - 21) < 20) {
                    zone = 2;
                }
                if ((u_short)(humanSectionGap - 13) < 8) {
                    zone = 1;
                }
                if ((u_short)(humanSectionGap + 8) < 21) {
                    zone = 0;
                }
                if ((u_short)(humanSectionGap + 20) < 12) {
                    zone = -1;
                }
                if ((u_short)(humanSectionGap + 40) < 20) {
                    zone = -2;
                }
                if ((u_short)(humanSectionGap + 80) < 40) {
                    zone = -3;
                }
                steerBias = (portPal ? classSteerPal : classSteer)[shipClassIndex];
                rivalNo = humanNo;
                rival = ships + rivalNo;
                steer = steerBias;
                humanMoveDist = rival->moveDist;
                if (steerBias < 0) {
                    steerBias += 7;
                }
                numToSpeed = ship->numToSpeed;
                boostStep = (u_short)((u_int)steerBias >> 3);
                if ((numToSpeed == 0) && (getShipBehindLAP(ships, shipNo) == rivalNo) && (activeShipCount >= 4)) {
                    packDiff = (u_short)raceLines[ships[getShipInfrontLAP(ships, getShipInfrontLAP(ships, shipNo))].nearSecNo].distance - (u_short)raceLines[rival->nearSecNo].distance;
                    packGap = packDiff;
                    if ((short)packDiff < 0) {
                        packGap = numTrackSections + packDiff;
                    }
                    if ((u_short)(PortSectionGap(packGap) - 1) < 39) { /* Port */
                        blocked = 1;
                    }
                }
                if ((blocked == 0) && (ships[shipNo].moveDist < humanMoveDist)) {
                    if ((zone == 2) || (zone == -2)) {
                        if ((((short)classSpeedLimit[shipClassIndex] / 2) < ships[humanNo].speed) && (((attr = ship->combatAttr) & DRONE_AMBUSHER) || (attr & DRONE_HUNTER))) {
                            currentSpeed = ship->speed;
                            if (currentSpeed <= (ship->remoteMax + (steer / 4))) {
                                ship->speed = currentSpeed + (ship->remoteMagnitude + (boostStep / 4));
                            }
                        }
                    }
                    if ((ships[shipNo].moveDist < humanMoveDist) && (((u_short)zone < 2U) || (zone == -1)) && (((short)classSpeedLimit[shipClassIndex] / 2) < ships[humanNo].speed) && (((attr = ship->combatAttr) & DRONE_AMBUSHER) || (attr & DRONE_HUNTER))) {
                        currentSpeed = ship->speed;
                        if ((ship->remoteMax + (steer / 2)) >= currentSpeed) {
                            ship->speed = currentSpeed + (ship->remoteMagnitude + (boostStep / 2));
                        }
                    }
                }
            }
            /* Fire the drone's weapon according to its temperament and the zone: rockets, missiles and bolts
               from well behind the human ship (an ambusher's untargeted, a hunter's at it), mines from just ahead
               of it, a shield when ahead. */
            weapon = ship->weapon;
            weaponType = weapon;
            if ((weaponType != WEAPON_NONE) && (zone != 100) && !(ships[humanNo].combatAttr & DESTROYED)) {
                attr = ship->combatAttr;
                if (attr & DRONE_AMBUSHER) {
                    if ((zone == -3) && (((u_int)(weapon - 1) < 2U) || (weaponType == WEAPON_ELECTROBOLT))) {
                        if (weaponType == WEAPON_ROCKET) PlayNote(SFX_ROCKET, 0x1FE, 15, 15, 256);
                        if (weaponType == WEAPON_MISSILE) PlayNote(SFX_MISSILE, 0x1FE, 15, 15, 256);
                        if (weaponType == WEAPON_ELECTROBOLT) PlayNote(SFX_SHOCKWAVE, 0x1FE, 15, 15, 256);
                        ship->targetShip = -1;
                        FireWeapon(ship, weaponIndex, shipNo, ship->weapon);
                    } else if (zone == 1) {
                        if (weapon == WEAPON_MINE) {
                            FireWeapon(ship, weaponIndex, shipNo, ship->weapon);
                            PlayNote(SFX_MINES, 470, 15, 15, 256);
                        } else if ((weapon == WEAPON_MISSILE) && (gameType == weapon)) { /* gameType 2: single player */
                            ship->targetShip = (u_char)humanNo;
                            FireWeapon(ship, weaponIndex, shipNo, ship->weapon);
                            PlayNote(SFX_MISSILE, 510, 15, 15, 256);
                        }
                    }
                } else if (attr & DRONE_HUNTER) {
                    if (((u_short)(zone + 3) < 2U) && (((u_int)(weapon - 1) < 2U) || (weaponType == WEAPON_ELECTROBOLT))) {
                        ship->targetShip = (u_char)humanNo;
                        FireWeapon(ship, weaponIndex, shipNo, ship->weapon);
                        if (weaponType == WEAPON_ROCKET) PlayNote(SFX_ROCKET, 0x1FE, 15, 15, 256);
                        if (weaponType == WEAPON_MISSILE) PlayNote(SFX_MISSILE, 0x1FE, 15, 15, 256);
                        if (weaponType == WEAPON_ELECTROBOLT) PlayNote(SFX_SHOCKWAVE, 0x1FE, 15, 15, 256);
                    }
                    if (zone == 1) {
                        if (weapon == WEAPON_MINE) {
                            FireWeapon(ship, weaponIndex, shipNo, ship->weapon);
                            PlayNote(SFX_MINES, 470, 15, 15, 256);
                        } else if ((weapon == WEAPON_MISSILE) && (gameType == weapon)) { /* gameType 2: single player */
                            ship->targetShip = (u_char)humanNo;
                            FireWeapon(ship, weaponIndex, shipNo, ship->weapon);
                            PlayNote(SFX_MISSILE, 510, 15, 15, 256);
                        }
                    }
                }
                if ((weapon == WEAPON_SHIELD) && ((u_short)(zone - 1) < 3U)) {
                    FireWeapon(ship, weaponIndex, shipNo, ship->weapon);
                }
            }
        }
        /* Pick the branch to take at a junction: pit lane when due, otherwise at random. */
        section = ship->nearTrkSect->prevSection.ptr;
        for (i = 0; i < 4; i++) {
            section = section->nextSection.ptr;
        }
        if ((section->junction.ptr != (TrackSection *)-1) && (section->junction.ptr->flags & TRACK_JUNCTION_START)) {
            if ((section->secNo == pitLaneSection1[clipLevel]) || (section->secNo == pitLaneSection2[clipLevel])) {
                ship->attr &= ~JUNC_LEFT;
                if (shipDamage[shipNo] > 0) {
                    ship->attr |= pitLaneDirection[clipLevel];
                } else {
                    ship->attr |= pitLaneDirection[clipLevel] ^ JUNC_LEFT;
                }
            } else {
                decide = newRand() % 2;
                if (decide == 0) {
                    ship->attr |= JUNC_LEFT;
                } else {
                    ship->attr &= ~JUNC_LEFT;
                }
            }
        }
        section = ship->nearTrkSect->prevSection.ptr;
        for (i = 0; i < 4; i++) {
            if ((section->junction.ptr != (TrackSection *)-1) && (section->junction.ptr->flags & TRACK_JUNCTION_START)
                && (ship->attr & JUNC_LEFT)) {
                section = section->junction.ptr;
            } else {
                section = section->nextSection.ptr;
            }
        }
        /* Target velocity along the track, bled off by turning, then the pull towards the racing line. */
        nextSection = section->nextSection.ptr;
        nearSect = ship->nearTrkSect;
        if (PortNewTrackDressed()) { /* Port: aim no further than the lip of a gap */
            TrackSection *lip = nearSect;

            for (i = 0; i < 4 && !(lip->flags & TRACK_JUMP); i++) lip = lip->nextSection.ptr;
            if (lip->flags & TRACK_JUMP) {
                section = lip->prevSection.ptr;
                nextSection = lip;
            }
        }
        ship->speed -= abs(ship->speed * PAL_SPEED_INV(ship->vhdg)) >> 14;
        ship->speed -= abs(ship->speed * PAL_SPEED_INV(ship->vpitch)) >> 14;
        section = ship->nearTrkSect;
        if ((nearSect->flags & TRACK_JUMP) || (nearSect->nextSection.ptr->flags & TRACK_JUMP)
            || (nearSect->prevSection.ptr->flags & TRACK_JUMP)
            || (nearSect->nextSection.ptr->nextSection.ptr->flags & TRACK_JUMP)
            || (nearSect->nextSection.ptr->nextSection.ptr->nextSection.ptr->flags & TRACK_JUMP)) {
            targetVector.vx = ship->nearTrkSect->centre.vx - ship->nearTrkSect->prevSection.ptr->centre.vx;
            targetVector.vy = ship->nearTrkSect->centre.vy - ship->nearTrkSect->prevSection.ptr->centre.vy;
            targetVector.vz = ship->nearTrkSect->centre.vz - ship->nearTrkSect->prevSection.ptr->centre.vz;
            if ((nearSect->prevSection.ptr->flags & TRACK_JUMP) && PortNewTrackDressed()) { /* Port: too far back */
                targetVector.vx = nearSect->nextSection.ptr->centre.vx - nearSect->centre.vx;
                targetVector.vy = nearSect->nextSection.ptr->centre.vy - nearSect->centre.vy;
                targetVector.vz = nearSect->nextSection.ptr->centre.vz - nearSect->centre.vz;
            }
        } else {
            targetVector.vx = nextSection->centre.vx - section->centre.vx;
            targetVector.vy = nextSection->centre.vy - section->centre.vy;
            targetVector.vz = nextSection->centre.vz - section->centre.vz;
        }
        magnitude = GetMagnitude(targetVector);
        targetVector.vx = (targetVector.vx * ship->speed) / magnitude;
        targetVector.vy = (targetVector.vy * ship->speed) / magnitude;
        targetVector.vz = (targetVector.vz * ship->speed) / magnitude;
        path1.vx = section->centre.vx + offset.vx;
        path1.vy = section->centre.vy + offset.vy;
        path1.vz = section->centre.vz + offset.vz;
        path2.vx = nextSection->centre.vx + offset.vx;
        path2.vy = nextSection->centre.vy + offset.vy;
        path2.vz = nextSection->centre.vz + offset.vz;
        GetTargetPos(&bestPath, ship->ppivot, path2, path1);
        ship->apivot.vx = targetVector.vx + (bestPath.vx - ship->ppivot.vx);
        ship->apivot.vy = targetVector.vy + (bestPath.vy - ship->ppivot.vy);
        ship->apivot.vz = targetVector.vz + (bestPath.vz - ship->ppivot.vz);
        PAL_SPEED_UP(ship->apivot.vx);
        PAL_SPEED_UP(ship->apivot.vy);
        PAL_SPEED_UP(ship->apivot.vz);
        ship->vpivot.vx = ship->vpivot.vx + ship->apivot.vx;
        ship->vpivot.vy = ship->vpivot.vy + ship->apivot.vy;
        ship->vpivot.vz = ship->vpivot.vz + ship->apivot.vz;
        /* Speed-up pads boost the drone when it drives over them on the matching side. */
        calcMyXPos(ships, shipNo, &lateral, &along);
        if ((face->flags & SPEED_UP) && (lateral < 0)) {
            ship->speed = ship->speed + PortPadPush(speedBonus.value[shipClassIndex]); /* Port */
        }
        face++;
        if ((face->flags & SPEED_UP) && (lateral > 0)) {
            ship->speed = ship->speed + PortPadPush(speedBonus.value[shipClassIndex]); /* Port */
        }
        facePoint.vx = track->vertices[face->vertex[0]].vx;
        facePoint.vy = track->vertices[face->vertex[0]].vy;
        facePoint.vz = track->vertices[face->vertex[0]].vz;
        alpha = PlaneLineCollision(facePoint, ship->ppivot, face->normal);
        if (alpha < 50) {
            alpha = 50;
        }
        ship->apivot.vx = ((face->normal.vx * TARGETHEIGHT * TRACK_MAGNET) / alpha - (face->normal.vx * TRACK_MAGNET)) >> 8;
        ship->apivot.vy = ((face->normal.vy * TARGETHEIGHT * TRACK_MAGNET) / alpha - (face->normal.vy * TRACK_MAGNET)) >> 8;
        ship->apivot.vz = ((face->normal.vz * TARGETHEIGHT * TRACK_MAGNET) / alpha - (face->normal.vz * TRACK_MAGNET)) >> 8;
        ship->vpivot.vx += ship->apivot.vx;
        ship->vpivot.vy += ship->apivot.vy;
        ship->vpivot.vz += ship->apivot.vz;
        /* Heading, pitch and roll follow the target direction. */
        horizontalDistance = SquareRoot0(targetVector.vx * targetVector.vx + targetVector.vz * targetVector.vz);
        ship->vhdg = -ratan2(targetVector.vx, targetVector.vz) - ship->hdg;
        ship->vhdg += ship->ahdg;
        ship->ahdg -= ship->ahdg >> 3;
        if (ship->vhdg > 2048) {
            ship->vhdg = ship->vhdg - 4096;
        } else if (ship->vhdg < -2048) {
            ship->vhdg = ship->vhdg + 4096;
        }
        PAL_SPEED_UP(ship->vhdg);
        ship->hdg += ship->vhdg >> 4;
        ship->vpitch = -ratan2(targetVector.vy, horizontalDistance) - ship->pitch;
        PAL_SPEED_UP(ship->vpitch);
        ship->pitch += ship->vpitch >> 4;
        ship->vroll += sar(ship->vhdg, 2); /* Port: the console call left the old pitch in $a2, which sar never reads */
        ship->vroll -= ship->vroll >> 1;
        ship->roll += ship->vroll;
        ship->roll -= ship->roll >> 3;
        facePoint.vx = track->vertices[face->vertex[0]].vx;
        facePoint.vy = track->vertices[face->vertex[0]].vy;
        facePoint.vz = track->vertices[face->vertex[0]].vz;
        if (ship->autopilotCount > 0) {
            alpha = PlaneLineCollision(facePoint, ship->ppivot, face->normal);
            if (alpha < -300) {
                alpha = -300;
            }
            DroneShip2TrackBase(ship, face, alpha);
            section = ship->nearTrkSect;
            nextSection = section->nextSection.ptr;
            direction.vx = nextSection->centre.vx - section->centre.vx;
            direction.vy = nextSection->centre.vy - ship->nearTrkSect->centre.vy;
            direction.vz = nextSection->centre.vz - ship->nearTrkSect->centre.vz;
            if (((direction.vx * ship->unitVecNose.vx) + (direction.vy * ship->unitVecNose.vy) + (direction.vz * ship->unitVecNose.vz)) < 0) {
                ship->attr &= ~DIRECTION;
            } else {
                ship->attr |= DIRECTION;
            }
        }
    } else if (!crossed) {
        section = ship->nearTrkSect->nextSection.ptr->nextSection.ptr;
        nextSection = section->nextSection.ptr;
        moveDownCentre(&offset, humanShip, face, shipNo);
        ship->speed -= abs(ship->speed * ship->vhdg) >> 14;
        targetVector.vx = nextSection->centre.vx - section->centre.vx;
        targetVector.vy = nextSection->centre.vy - section->centre.vy;
        targetVector.vz = nextSection->centre.vz - section->centre.vz;
        magnitude = GetMagnitude(targetVector);
        targetVector.vx = (targetVector.vx * ship->speed) / magnitude;
        speedZ = targetVector.vz * ship->speed;
        targetVector.vy = 500;
        targetVector.vz = speedZ / magnitude;
        GetTargetPos(&bestPath, ship->ppivot, nextSection->centre, ship->nearTrkSect->centre);
        ship->apivot.vx = targetVector.vx + ((bestPath.vx - ship->ppivot.vx) >> 1);
        ship->apivot.vy = targetVector.vy;
        ship->apivot.vz = targetVector.vz + ((bestPath.vz - ship->ppivot.vz) >> 1);
        PAL_SPEED_UP(ship->apivot.vx);
        PAL_SPEED_UP(ship->apivot.vy);
        PAL_SPEED_UP(ship->apivot.vz);
        ship->vpivot.vx += ship->apivot.vx;
        ship->vpivot.vy += ship->apivot.vy;
        ship->vpivot.vz += ship->apivot.vz;
        ship->vpitch = -200 - ship->pitch;
        ship->pitch += ship->vpitch >> 4;
        ship->vhdg = -ratan2(targetVector.vx, targetVector.vz) - ship->hdg;
        if (ship->vhdg > 2048) {
            ship->vhdg = ship->vhdg - 4096;
        } else if (ship->vhdg < -2048) {
            ship->vhdg = ship->vhdg + 4096;
        }
        ship->hdg += ship->vhdg >> 4;
    }
    if (!crossed) {
        ship->vpivot.vx -= ship->vpivot.vx >> 3;
        ship->vpivot.vy -= ship->vpivot.vy >> 3;
        ship->vpivot.vz -= ship->vpivot.vz >> 3;
        ship->ppivot.vx += ship->vpivot.vx >> 6;
        ship->ppivot.vy += ship->vpivot.vy >> 6;
        ship->ppivot.vz += ship->vpivot.vz >> 6;
    }
    if (ship->attr & ELECTROED) {
        ship->ppivot.vx += (newRand() - 0x4000) % 20;
        ship->ppivot.vy += (newRand() - 0x4000) % 20;
        ship->ppivot.vz += (newRand() - 0x4000) % 20;
        ship->electroCount--;
        if (ship->electroCount <= 0) {
            ship->electroCount = 0;
            ship->attr &= ~ELECTROED;
        }
        if ((newRand() % 10) == 0) {
            ship->speed -= ship->speed >> 1;
        }
    }
    ship->hdg = ang(ship->hdg);
    ship->pitch = ang(ship->pitch);
    ship->roll = ang(ship->roll);
    if (ship->autopilotCount > 0) {
        if (control->pressed & CONTROL_DITCH) {
            ship->update = UpdatePlayerShip;
            ship->vhdg = 0;
            ship->autopilotCount = 0;
            if (shipNo == ownShip) {
                PlayNote(0x2E, 0xFF, 15, 15, 0x100);
            }
        } else {
            if (!PortAutopilotPatched()) { /* Port: the lockstep tests' autopilot keeps its count */
                ship->autopilotCount--;
            }
            if (ship->autopilotCount == 0) {
                if ((u_short)(ship->roll + 49) < 99) {
                    ship->update = UpdatePlayerShip;
                    ship->vhdg = 0;
                    return;
                }
                ship->autopilotCount = 1;
            }
        }
    }
}

/* Clears the offset from the racing line. */
void moveDownCentre(VECTOR *relative, ShipData *ships, Face *segment, int shipNo)
{
    relative->vx = 0;
    relative->vy = 0;
    relative->vz = 0;
}

/* Offset from the racing-line point for the ship's section to the start vertex of its face. */
void followRaceLine(VECTOR *relative, ShipData *ships, Face *segment, int ship)
{
    int        index;
    TrackData *t;

    index = ships[ship].nearSecNo;
    t = track;
    /* Port: racingLine[n].vx, vy and vz were another name for raceLines[n].x, y and z. */
    relative->vx = raceLines[index].x - t->vertices[segment->vertex[0]].vx;
    relative->vy = raceLines[index].y - t->vertices[segment->vertex[0]].vy;
    relative->vz = raceLines[index].z - t->vertices[segment->vertex[0]].vz;
}

/* Steers past the ship ahead when the two are level sideways and there is room beside it. */
void lookForWayPast(VECTOR *relative, ShipData *ships, short shipNo, short otherShip)
{
    short  otherLateral;
    short  otherWidth;
    short  lateral;
    short  width;
    short  rightGap;
    int    gap;
    int    negWidth;
    int    clear;
    Face  *face;

    clear = 0;
    face = &track->faces[ships[shipNo].nearTrkSect->faceStart];
    while (!(face->flags & TRACK_BASE)) {
        face++;
    }
    calcMyXPos(ships, otherShip, &otherLateral, &otherWidth);
    calcMyXPos(ships, shipNo, &lateral, &width);
    if (otherWidth < otherLateral) {
        otherLateral = otherWidth;
    }
    negWidth = -otherWidth;
    if (otherLateral < negWidth) {
        otherLateral = -otherWidth;
    }
    if (width < lateral) {
        lateral = width;
    }
    if (lateral < -width) {
        lateral = -width;
    }
    gap = abs(otherLateral - lateral);
    if (gap < 20) {
        gap = abs(negWidth - otherLateral);
        rightGap = otherWidth - otherLateral;
        if ((short)gap >= 21) {
            clear |= 1;
        }
        if (rightGap >= 21) {
            clear |= 2;
        }
        if ((otherLateral < lateral) && (clear & 2)) {
            goRight(relative, ships, face, shipNo);
            return;
        }
        if ((lateral < otherLateral) && (clear & 1)) {
            goLeft(relative, ships, face, shipNo);
        }
    } else {
        followRaceLine(relative, ships, face, shipNo);
    }
}

/* Lateral offset of the ship across its track base edge (also stored in lateralOffset), and the
   position of the section centre along that edge. */
void calcMyXPos(ShipData *ships, short shipNo, short *lateral, short *along)
{
    ShipData *ship;
    Face     *face;
    VECTOR    edge;
    VECTOR    fromCentre;
    VECTOR    fromSecond;

    face = &track->faces[ships[shipNo].nearTrkSect->faceStart];
    while (!(face->flags & TRACK_BASE)) {
        face++;
    }
    edge.vx = track->vertices[face->vertex[0]].vx - track->vertices[face->vertex[1]].vx;
    edge.vy = track->vertices[face->vertex[0]].vy - track->vertices[face->vertex[1]].vy;
    edge.vz = track->vertices[face->vertex[0]].vz - track->vertices[face->vertex[1]].vz;
    ship = &ships[shipNo];
    fromCentre.vx = ship->nearTrkSect->centre.vx - ship->ppivot.vx;
    fromCentre.vy = ship->nearTrkSect->centre.vy - ship->ppivot.vy;
    fromCentre.vz = ship->nearTrkSect->centre.vz - ship->ppivot.vz;
    fromSecond.vx = ship->nearTrkSect->centre.vx - track->vertices[face->vertex[1]].vx;
    fromSecond.vy = ship->nearTrkSect->centre.vy - track->vertices[face->vertex[1]].vy;
    fromSecond.vz = ship->nearTrkSect->centre.vz - track->vertices[face->vertex[1]].vz;
    *lateral = (int)-((fromCentre.vx * edge.vx) + (fromCentre.vy * edge.vy) + (fromCentre.vz * edge.vz)) >> 16;
    *along = ((fromSecond.vx * edge.vx) + (fromSecond.vy * edge.vy) + (fromSecond.vz * edge.vz)) >> 16;
    if (*lateral > 0) {
        ship->attr |= LSIDE;
    } else {
        ship->attr &= ~LSIDE;
    }
    ships[shipNo].lateralOffset = (u_short)*lateral;
}

/* Half the base-edge vector of the face, from its second vertex to its first. */
void goRight(VECTOR *result, ShipData *shipIndex, Face *facePtr, int shipNo)
{
    VECTOR faceVert1;
    VECTOR faceVert2;

    faceVert1.vx = track->vertices[facePtr->vertex[0]].vx;
    faceVert1.vy = track->vertices[facePtr->vertex[0]].vy;
    faceVert1.vz = track->vertices[facePtr->vertex[0]].vz;
    faceVert2.vx = track->vertices[facePtr->vertex[1]].vx;
    faceVert2.vy = track->vertices[facePtr->vertex[1]].vy;
    faceVert2.vz = track->vertices[facePtr->vertex[1]].vz;
    result->vx = (faceVert1.vx - faceVert2.vx) >> 1;
    result->vy = (faceVert1.vy - faceVert2.vy) >> 1;
    result->vz = (faceVert1.vz - faceVert2.vz) >> 1;
}

/* Half the base-edge vector of the face, from its first vertex to its second. */
void goLeft(VECTOR *result, ShipData *shipIndex, Face *facePtr, int shipNo)
{
    VECTOR faceVert1;
    VECTOR faceVert2;

    faceVert1.vx = track->vertices[facePtr->vertex[1]].vx;
    faceVert1.vy = track->vertices[facePtr->vertex[1]].vy;
    faceVert1.vz = track->vertices[facePtr->vertex[1]].vz;
    faceVert2.vx = track->vertices[facePtr->vertex[0]].vx;
    faceVert2.vy = track->vertices[facePtr->vertex[0]].vy;
    faceVert2.vz = track->vertices[facePtr->vertex[0]].vz;
    result->vx = (faceVert1.vx - faceVert2.vx) >> 1;
    result->vy = (faceVert1.vy - faceVert2.vy) >> 1;
    result->vz = (faceVert1.vz - faceVert2.vz) >> 1;
}

/* The nearest ship ahead in race order that is still running, or -1. */
short getShipInfrontLAP(ShipData *ships, short ship)
{
    short position;
    short attempts;
    short candidate;

    /* Port: shipOrder[n][0] was another name for shipRank[n].shipNo. */
    for (position = 0; position < activeShipCount; position++) {
        if (shipRank[position].shipNo == ship) {
            break;
        }
    }
    for (attempts = 0; attempts < 15; attempts++) {
        if (position == 0) {
            position = activeShipCount;
        }
        position--;
        candidate = shipRank[position].shipNo;
        if (!(ships[candidate].combatAttr & DESTROYED)) {
            if (candidate != ship) {
                return candidate;
            }
        }
    }
    return -1;
}

/* The nearest running ship behind in race order, or -1. */
short getShipBehindLAP(ShipData *ships, short ship)
{
    short position;
    short attempts;
    short candidate;

    for (position = 0; position < activeShipCount; position++) {
        if (shipRank[position].shipNo == ship) {
            break;
        }
    }
    for (attempts = 0; attempts < 15; attempts++) {
        position++;
        if (position >= activeShipCount) {
            position = 0;
        }
        candidate = shipRank[position].shipNo;
        if (!(ships[candidate].combatAttr & DESTROYED)) {
            if (candidate != ship) {
                return candidate;
            }
        }
    }
    return -1;
}

/* Sets a drone's speed from its own speed limit, clamped to its top speed, and clears its turn. */
void humanToDroneSpeed(ShipData *ships, int shipNo)
{
    ShipData *ship;
    int       speed;

    ship = &ships[shipNo];
    speed = ship->moveDist * 9;
    if (ship->remoteMax < speed) {
        speed = ship->remoteMax;
    }
    ship->speed = speed;
    ship->numToSpeed = 0;
    ship->ahdg = 0;
}
