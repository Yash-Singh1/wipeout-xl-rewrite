#!/usr/bin/env python3
"""Makes the port's own tracks: tools/tracks/build.py [NAME ...] [--plan DIR] [--out DIR]

Each track is a script in tools/tracks/designs with a function make() that gives a kit.Track; its file goes to
assets/tracks/NAME.trk, which the program is built with. --plan also draws its map. See tools/tracks/README.md."""
import argparse
import importlib
import os
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.dont_write_bytecode = True

from kit import clearance, plan, write  # noqa: E402


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument('names', nargs='*')
    parser.add_argument('--check', action='store_true', help='reject scenery obstructing any lane')
    parser.add_argument('--plan', help='a folder for the maps')
    parser.add_argument('--textures', help='a folder for sheets of the textures')
    parser.add_argument('--out', default=os.path.join(HERE, '..', '..', 'assets', 'tracks'))
    args = parser.parse_args()
    names = args.names or sorted(f[:-3] for f in os.listdir(os.path.join(HERE, 'designs')) if f.endswith('.py') and f[0] != '_')
    os.makedirs(args.out, exist_ok=True)
    for name in names:
        began = time.time()
        track = importlib.import_module('designs.' + name).make()
        print('== %s (%s)' % (track.name, name))
        if args.check:
            problems = list(clearance.intrusions(track))
            if problems:
                sys.exit('\n'.join(problems))
        print(write(os.path.join(args.out, name + '.trk'), track))
        if args.plan:
            os.makedirs(args.plan, exist_ok=True)
            print(plan.draw(track, os.path.join(args.plan, name + '.png')))
        if args.textures:
            os.makedirs(args.textures, exist_ok=True)
            print(plan.sheet(track, os.path.join(args.textures, name + '-textures.png')))
        print('(%.1f s)' % (time.time() - began))


if __name__ == '__main__':
    main()
