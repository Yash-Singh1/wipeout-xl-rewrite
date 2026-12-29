#!/usr/bin/env python3
"""Bundle a self-contained circuit viewer with the supplied .trk files or the five Concept courses."""
import argparse
import base64
import json
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]


def save(paths, out):
    packages = []
    for path in paths:
        data = path.read_bytes()
        if data[:4] != b'XLT1' or len(data) > 16 * 1024**2:
            raise ValueError(f'Expected an XLT1 package in {path}')
        packages.append(base64.b64encode(data).decode('ascii'))
    template = (HERE / 'viewer.html').read_text(encoding='utf-8')
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_text(template.replace('/*packages*/[]', json.dumps(packages)), encoding='utf-8')
    return out


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('tracks', nargs='*', type=Path)
    parser.add_argument('--out', type=Path, default=ROOT / 'build' / 'track-review' / 'viewer.html')
    args = parser.parse_args()
    default = [ROOT / 'assets' / 'tracks' / (n + '.trk') for n in ('karman', 'theed', 'kobe', 'hekla', 'tibanna')]
    print(save(args.tracks or default, args.out))
