#!/usr/bin/env python3
"""Drives tracks with the test player (WIPEOUT_BOT, game/src/portbot.c), hidden, to see how hard they are.


`xl` drives XL's own tracks (the classes a new player has), to compare. For each race it prints the laps' times, the
place, the knocks (speed lost at once), the shield left, the rescues, and the least the clock had left."""
import argparse
import math
import os
from pathlib import Path
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import shoot  # noqa: E402

XL = [("Talon's Reach", 0, 0), ('Sagarmatha', 0, 1), ('Valparaiso', 1, 0), ('Phenitia Park', 1, 1),
      ("Gare d'Europa", 2, 0), ('Odessa Keys', 2, 1)]
DRIVERS = {'average': '1.3,6,0,450,900', 'good': '1.3,2,0,450,900'}
FIELDS = 'frame lap section speed damage place clock count attr x y z angle buttons'.split()


def race(track, row=5, index=0, bot=DRIVERS['average'], frames=9000, more=None, sheet=None, events=None):
    """The frames of a race: a list of dicts."""
    with tempfile.TemporaryDirectory() as work:
        log = os.path.join(work, 'log')
        env = {'WIPEOUT_BOT': bot, 'WIPEOUT_BOT_LOG': log, 'WIPEOUT_CHECKPOINT_LOG': '', 'WIPEOUT_RENDER_SCALE': '1'}
        if events is not None:
            env['WIPEOUT_TRACK_EVENTS'] = '1'
        env.update(more or {})
        _, pictures, output = shoot.run(track, os.path.join(work, 'out'), frames, every=120 if sheet else 0,
                                        first=3700, size='320x240', autopilot='0', row=row, index=index, more=env)
        if sheet:
            if track and 'track %s: loaded ' % os.path.abspath(track) not in output:
                raise RuntimeError('Game did not load %s. Check WIPEOUT_GAME and rebuild the port.' % track)
            if not shoot.sheet(pictures, sheet, width=240):
                raise RuntimeError('No frames captured for %s' % track)
        if events is not None:
            for line in output.splitlines():
                if line.startswith('track-event '):
                    _, lap, tick, section, model = line.split(maxsplit=4)
                    events.append(dict(lap=int(lap), tick=int(tick), section=int(section), model=model))
        rows = []
        if os.path.exists(log):
            for line in Path(log).read_text().splitlines():
                w = line.split()
                if len(w) == len(FIELDS):
                    rows.append(dict(zip(FIELDS, [int(v) for v in w[:8]] + [int(w[8])] + [float(v) for v in w[9:13]] + [int(w[13], 16)])))
        return rows


def summary(rows):
    if not rows:
        return dict(laps=[], text='no race')
    starts = {}
    for r in rows:
        starts.setdefault(r['lap'], r['frame'])
    laps = [(starts[n + 1] - starts[n]) / 30 for n in sorted(starts) if n >= 1 and n + 1 in starts]
    raced = [r for r in rows if r['lap'] >= 1]
    knocks = {}
    for a, b in zip(raced, raced[1:]):
        if a['speed'] - b['speed'] > 45 and not b['attr'] & 0x400:
            knocks.setdefault(b['section'] // 4 * 4, []).append(a['speed'] - b['speed'])
    rescues = [b['section'] for a, b in zip(raced, raced[1:]) if b['attr'] & 0x400 and not a['attr'] & 0x400]
    end = raced[-1] if raced else rows[-1]
    top = max(r['speed'] for r in rows)
    mean = sum(r['speed'] for r in raced) / max(1, len(raced))
    # NTSC control updates run at 30 Hz. The HUD clock counts 60 Hz fields.
    clock = min((r['clock'] for r in raced), default=0) / 60
    return dict(laps=laps, knocks=knocks, rescues=rescues, place=end['place'], damage=end['damage'], top=top, mean=mean,
                clock=clock, sections=max(r['section'] for r in rows) + 1,
                text='laps %-20s place %2d  knocks %3d  shield %3d  rescues %d  clock at least %4.1f s  speed %d (top %d)' % (
                    ' '.join('%.1f' % t for t in laps), end['place'], sum(len(v) for v in knocks.values()), max(0, 100 - end['damage']),
                    len(rescues), clock, mean, top))


def gates(track, ratio=1.5):
    """The seconds to give each gate (Track.seconds): what XL's autopilot takes from it to the next, half as long again, as
    XL's own tracks do (tools/checkpoint_times.py)."""
    with tempfile.TemporaryDirectory() as work:
        passes, _, _ = shoot.run(track, work, 12000, every=0, size='320x240', more={'WIPEOUT_RENDER_SCALE': '1'})
    slowest = {}
    late = [(gate, frame) for gate, frame, lap in passes if lap >= 2]
    for (gate, frame), (_, after) in zip(late, late[1:]):
        slowest[gate] = max(slowest.get(gate, 0), (after - frame) / 30)
    return {g: (round(t, 1), math.ceil(t * ratio)) for g, t in sorted(slowest.items())}


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument('tracks', nargs='+')
    ap.add_argument('--driver', default='average', help='average, good or WIPEOUT_BOT\'s numbers')
    ap.add_argument('--frames', type=int, default=10000)
    ap.add_argument('--where', action='store_true', help='where the knocks were')
    ap.add_argument('--gates', action='store_true', help='the seconds each gate should give, instead')
    args = ap.parse_args()
    if args.gates:
        for t in args.tracks:
            print(os.path.basename(t), gates(t))
        return
    bot = DRIVERS.get(args.driver, args.driver)
    jobs = []
    for t in args.tracks:
        if t == 'xl':
            jobs += [(name, None, row, index) for name, row, index in XL]
        else:
            jobs.append((os.path.basename(t), t, 5, 0))
    with ThreadPoolExecutor(4) as pool:
        made = pool.map(lambda j: summary(race(j[1], j[2], j[3], bot, args.frames)), jobs)
        for job, s in zip(jobs, made):
            print('%-14s %s' % (job[0], s['text']))
            if args.where and s.get('knocks') is not None:
                print('    knocks at', {k: len(v) for k, v in sorted(s['knocks'].items())}, 'rescues at', s['rescues'])
            sys.stdout.flush()


if __name__ == '__main__':
    main()
