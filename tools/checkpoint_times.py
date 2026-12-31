#!/usr/bin/env python3
"""Times the guest tracks' checkpoints, for platform/original.c's GateSeconds tables.

    WIPEOUT_XL_DISC=XL.cue WIPEOUT_ORIGINAL=WIPEOUT.7z WIPEOUT_64=WIPEOUT64.z64 \\
        tools/checkpoint_times.py [--ratio 1.5] [--tracks 0-20] [--game build/mac/wipeoutxl]

Races each guest (the class menu's WIPEOUT line, in its order: the original's tracks the copy has, then Wipeout
64's) in an arcade race, hidden, the player's ship on XL's autopilot (WIPEOUT_AUTOPILOT) and the clock kept from
running out (WIPEOUT_CHECKPOINT_LOG), for three laps. For each it prints the slowest time from each gate to the
next on the second and third laps, and the seconds to give each gate: that time --ratio times, rounded up.

The ratio: XL's own tracks give their gates about half as long again as the autopilot takes (each lap's gates
add 1.46 to 1.71 times the autopilot's lap at Venom and Rapier), so 1.5 makes a guest about as generous as
them. A run takes some 20 seconds.
"""
import argparse
import sys

from tracks import shoot


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--ratio", type=float, default=1.5, help="the seconds given for each second the autopilot takes")
    parser.add_argument("--tracks", default="0-20", help="the guests to time (their places on the WIPEOUT line)")
    parser.add_argument("--game", help="game executable (defaults to WIPEOUT_GAME or build/mac/wipeoutxl)")
    args = parser.parse_args()
    first, _, last = args.tracks.partition("-")
    for track in range(int(first), int(last or first) + 1):
        passes, _, _ = shoot.run(None, None, 60000, every=0, size="320x240", scale=1,
                                 game=args.game, row=4, index=track)
        times = shoot.gate_times(passes, args.ratio)
        if list(times) == [0, 1, 2]:
            durations, seconds = zip(*times.values())
            print("guest %2d: %s s  {{%d, %d, %d}}" % (track, " ".join("%4.1f" % t for t in durations), *seconds))
        elif list(times) == [0, 1]:
            # Some Wipeout 64 courses have only two gates. Don't invent a third table entry.
            print("guest %2d: two gates observed, %.1f %.1f s" % (track, times[0][0], times[1][0]))
        else:
            print("guest %2d: incomplete gate timings (%s)" % (track, passes))
        sys.stdout.flush()


if __name__ == "__main__":
    main()
