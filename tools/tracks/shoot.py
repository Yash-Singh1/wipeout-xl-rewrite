#!/usr/bin/env python3
"""Races a track hidden, the player's ship on XL's autopilot, and keeps pictures of it (and times).

    WIPEOUT_XL_DISC=XL.cue tools/tracks/shoot.py assets/tracks/NAME.trk OUT [--every 60] [--frames 6500] [--scale 2]
        [--menu] [--across 5] [--wide]

OUT gets the pictures (NNNNNN.png, by game frame), a contact sheet and the times at the gates. --menu keeps pictures
of the class menu instead. The race goes as fast as the computer can draw it."""
import argparse
import glob
import math
import os
from pathlib import Path
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))


def keys(path, menu_only=False, track=0, row=5, bot_frames=0):
    events = ['100 pad attach ps5']

    def press(frame, button):
        events.extend(['%d pad down %s' % (frame, button), '%d pad up %s' % (frame + 4, button)])

    press(1500, 'start')
    frame = 1900
    for button in ['dpup', 'dpright', 'dpright', 'a']:
        press(frame, button)
        frame += 60
    frame += 200
    for _ in range(row):
        press(frame, 'dpdown')
        frame += 40
    for _ in range(track):
        press(frame, 'dpright')
        frame += 30
    shown = frame
    frame += 100
    if not menu_only:
        press(frame, 'a')
        frame += 300
        press(frame, 'dpdown')
        frame += 60
        for _ in range(4):
            press(frame, 'a')
            frame += 150
    # The bot takes over after the game's idle check reads the pad.
    # Keep the test from going into attract mode after two minutes.
    for tick in range(7800, bot_frames, 4800):
        press(tick, 'a')
    with open(path, 'w') as f:
        f.write('\n'.join(sorted(events, key=lambda line: int(line.split()[0]))) + '\n')
    return shown


def run(track, out, frames, every=60, first=0, last=None, scale=2, menu=False, size='640x480', wide=False, more=None, index=0,
        game=None, autopilot='all', row=5):
    """Return gate passes (gate, frame, lap), image paths and game output. Use out=None with every=0 for timing only."""
    if not os.environ.get('WIPEOUT_XL_DISC'):
        sys.exit('set WIPEOUT_XL_DISC to your disc image')
    if every or menu:
        os.makedirs(out, exist_ok=True)
    with tempfile.TemporaryDirectory() as work:
        bot_frames = frames if more and more.get('WIPEOUT_BOT') else 0
        shown = keys(os.path.join(work, 'keys'), menu, index, row, bot_frames)
        if menu:
            first, last, frames, every = shown + 40, shown + 100, shown + 130, 30
        log = os.path.join(work, 'gates')
        env = dict(os.environ, WIPEOUT_AUTOPILOT=autopilot, WIPEOUT_CHECKPOINT_LOG=log, WIPEOUT_FIXED_STEP='1', WIPEOUT_SKIP_LOGOS='1',
                   WIPEOUT_HIDDEN='1', WIPEOUT_MUTE='1', WIPEOUT_NO_GAMEPAD='1', WIPEOUT_CD_SPEED='8', WIPEOUT_FRAMES=str(frames),
                   WIPEOUT_SAVE_DIR=os.path.join(work, 'saves') + '/', WIPEOUT_KEYS=os.path.join(work, 'keys'),
                   WIPEOUT_RENDER_SCALE=str(scale), WIPEOUT_WIDESCREEN='1' if wide else '0')
        env.pop('WIPEOUT_CONCEPT_TRACKS', None)
        env.pop('WIPEOUT_TRACK_FILE', None)
        # Concept tests opt in and scroll to the last row. An inherited guest disc would
        # add a WIPEOUT row below it and silently race a different course.
        if row == 5:
            env['WIPEOUT_CONCEPT_TRACKS'] = '1'
            env.pop('WIPEOUT_ORIGINAL', None)
            env.pop('WIPEOUT_64', None)
        if track:
            env['WIPEOUT_TRACK_FILE'] = track
        if every:
            env.update(WIPEOUT_CAPTURE_DIR=work, WIPEOUT_CAPTURE_EVERY=str(every), WIPEOUT_CAPTURE_FROM=str(first),
                       WIPEOUT_CAPTURE_TO=str(last or frames))
        env.update(more or {})
        os.makedirs(os.path.join(work, 'saves'))
        # Resolve caller-relative inputs before running from the temporary save directory.
        for var in ('WIPEOUT_XL_DISC', 'WIPEOUT_ORIGINAL', 'WIPEOUT_64', 'WIPEOUT_TRACK_DIR', 'WIPEOUT_TRACK_FILE'):
            if env.get(var):
                env[var] = os.path.abspath(env[var])
        game = game or env.get('WIPEOUT_GAME') or os.path.join(ROOT, 'build', 'mac', 'wipeoutxl')
        if os.path.dirname(game):
            game = os.path.abspath(game)
        p = subprocess.run([game, '--window', size], env=env, capture_output=True, timeout=900, cwd=work)
        text = (p.stdout + p.stderr).decode(errors='replace')
        if p.returncode:
            raise RuntimeError('the game exited with %s\n%s' % (p.returncode, text[-1000:]))
        if 'rror' in text:
            sys.stderr.write('the game ended with %s\n%s\n' % (p.returncode, text[-400:]))
        passes = []
        if os.path.exists(log):
            for line in Path(log).read_text().splitlines():
                w = line.split()
                if w[0] == 'gate':
                    passes.append((int(w[1]), int(w[3]), int(w[5])))
        made = []
        if not every:
            return passes, made, text
        from PIL import Image
        for f in sorted(glob.glob(os.path.join(work, '*.ppm'))):
            name = os.path.join(out, ''.join(c for c in os.path.basename(f) if c.isdigit()).zfill(6) + '.png')
            Image.open(f).save(name)
            made.append(name)
        return passes, made, text


def gate_times(passes, ratio=1.5):
    """Slowest seconds per sector and suggested bonus, excluding the standing start."""
    flying = [(gate, frame) for gate, frame, lap in passes if lap >= 2]
    slowest = {}
    for (gate, frame), (_, after) in zip(flying, flying[1:]):
        slowest[gate] = max(slowest.get(gate, 0), (after - frame) / 30)
    return {gate: (round(t, 1), math.ceil(t * ratio)) for gate, t in sorted(slowest.items())}


def sheet(paths, out, across=5, width=400):
    from PIL import Image
    ims = [Image.open(p) for p in paths]
    if not ims:
        return None
    h = width * ims[0].height // ims[0].width
    whole = Image.new('RGB', (across * width, (len(ims) + across - 1) // across * h))
    for i, im in enumerate(ims):
        whole.paste(im.resize((width, h), Image.LANCZOS), (i % across * width, i // across * h))
    whole.save(out)
    return out


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument('track')
    ap.add_argument('out')
    ap.add_argument('--every', type=int, default=60)
    ap.add_argument('--first', type=int, default=3500)
    ap.add_argument('--frames', type=int, default=6500)
    ap.add_argument('--scale', type=int, default=2)
    ap.add_argument('--menu', action='store_true')
    ap.add_argument('--across', type=int, default=5)
    ap.add_argument('--width', type=int, default=400)
    ap.add_argument('--wide', action='store_true')
    args = ap.parse_args()
    if os.path.isdir(args.out):
        for f in glob.glob(os.path.join(args.out, '[0-9]*.png')):
            os.remove(f)
    passes, made, text = run(args.track, args.out, args.frames, args.every, args.first, None, args.scale, args.menu, wide=args.wide)
    print('gates (gate, frame, lap):', passes)
    print(len(made), 'pictures;', sheet(made, os.path.join(args.out, 'sheet.png'), args.across, args.width))


if __name__ == '__main__':
    main()
