#!/usr/bin/env python3
"""Build Concept tracks from bundled names or trusted Python designs with a make() function."""
import argparse
import importlib
import os
from pathlib import Path
import re
import runpy
import sys
import time

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
sys.dont_write_bytecode = True

from kit import clearance, plan, write  # noqa: E402
from kit.disc import NoDisc  # noqa: E402

# Built beside the tools, where the game does not pick them up.
UNRELEASED = ('mojave', 'triton', 'isfjorden')


def starter(path):
    if path.suffix != '.py' or not re.fullmatch('[a-z][a-z0-9_]{0,14}', path.stem):
        sys.exit('Use a .py filename with 1-15 lowercase letters, numbers or underscores, starting with a letter.')
    source = (HERE / 'starter.py').read_text()
    path.parent.mkdir(parents=True, exist_ok=True)
    try:
        with path.open('x') as out:
            out.write(source.replace("'BREAKWATER'", repr(path.stem.upper().replace('_', ' ')))
                      .replace("'breakwater'", repr(path.stem)))
    except FileExistsError:
        sys.exit('Refusing to overwrite ' + str(path))
    print(path)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('names', nargs='*')
    parser.add_argument('--new', type=Path, help='create an editable design and exit')
    parser.add_argument('--check', action='store_true', help='check lane clearance and report overlapping model faces')
    parser.add_argument('--review', action='store_true', help='check clearance, draw a plan and test each route in the game')
    parser.add_argument('--frames', type=int, default=9000, help='fields per review run, including menu input')
    parser.add_argument('--plan', type=Path, help='a folder for the maps')
    parser.add_argument('--textures', type=Path, help='a folder for sheets of the textures')
    parser.add_argument('--out', type=Path, help='output folder (external designs default to build/ next to the script)')
    args = parser.parse_args()
    if args.new:
        if args.names:
            parser.error('--new takes only the path of the new design')
        return starter(args.new)
    if args.review:
        import review
        if not os.environ.get('WIPEOUT_XL_DISC'):
            parser.error('set WIPEOUT_XL_DISC to your disc image for --review')
    names = args.names or sorted(f.stem for f in (HERE / 'designs').glob('*.py') if not f.name.startswith('_'))
    passed = True
    for source in names:
        began = time.time()
        external = source.endswith('.py')
        name = Path(source).stem if external else source
        if external:
            out = args.out or Path(source).parent / 'build'
        elif args.review:
            out = args.out or HERE.parents[1] / 'build' / 'track-review'
        elif name in UNRELEASED:
            out = args.out or HERE / 'unreleased'
        else:
            out = args.out or HERE.parents[1] / 'assets' / 'tracks'
        out.mkdir(parents=True, exist_ok=True)
        try:
            track = runpy.run_path(source)['make']() if external else importlib.import_module('designs.' + name).make()
        except NoDisc as why:
            if args.names:
                sys.exit(str(why))
            print('== skipped %s: %s' % (name, why))
            continue
        print('== %s (%s)' % (track.name, source), flush=True)
        if args.check or args.review:
            for warning in clearance.coplanar_overlaps(track):
                print('warning:', warning, file=sys.stderr)
            problems = list(clearance.intrusions(track))
            if problems:
                sys.exit('\n'.join(problems))
        path = out / (name + '.trk')
        print(write(path, track))
        if args.plan or args.review:
            maps = args.plan or out
            maps.mkdir(parents=True, exist_ok=True)
            print(plan.draw(track, maps / (name + '.png')), flush=True)
        if args.textures:
            args.textures.mkdir(parents=True, exist_ok=True)
            print(plan.sheet(track, args.textures / (name + '-textures.png')))
        if args.review and not review.run(track, path, args.frames):
            passed = False
        print('(%.1f s)' % (time.time() - began))
    if not passed:
        sys.exit('Review incomplete. Check route reports and contact sheets.')


if __name__ == '__main__':
    main()
