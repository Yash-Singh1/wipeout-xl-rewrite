#!/usr/bin/env python3
"""Makes a small disc image for the tests that need a disc in the drive but nothing of the game's (CMakeLists.txt
uses it when the game's own is not there): a data track with an empty ISO 9660 volume and two songs of 20 seconds.

    tools/iotest/make_disc.py FOLDER     (writes FOLDER/test.cue and its .bin files)
"""
import math
import os
import struct
import sys

NAME = "test"
DATA_SECTORS = 600
SONG_SECONDS = 20


def bcd(number):
    return number // 10 << 4 | number % 10


def data_sector(index, data=b""):
    """A MODE2 form 1 sector: sync, header, subheader, 2048 bytes; its error correction left empty."""
    at = index + 150
    header = bytes([bcd(at // 4500), bcd(at // 75 % 60), bcd(at % 75), 2])
    return b"\0" + b"\xff" * 10 + b"\0" + header + b"\0\0\x08\0" * 2 + data.ljust(2048, b"\0") + bytes(280)


def song(track):
    """One second of two tones, repeated: each track's own."""
    second = b"".join(struct.pack("<hh", round(8000 * math.sin(2 * math.pi * 220 * track * n / 44100)),
                                  round(8000 * math.sin(2 * math.pi * 330 * track * n / 44100))) for n in range(44100))
    return second * SONG_SECONDS


def main():
    folder = sys.argv[1]
    os.makedirs(folder, exist_ok=True)
    cue = ""
    for track in (1, 2, 3):
        name = f"{NAME} (Track {track:02}).bin"
        with open(os.path.join(folder, name), "wb") as f:
            if track == 1:
                for index in range(DATA_SECTORS):
                    f.write(data_sector(index, b"\1CD001\1" if index == 16 else b""))
                cue += f'FILE "{name}" BINARY\n  TRACK 01 MODE2/2352\n    INDEX 01 00:00:00\n'
            else:
                f.write(bytes(2352 * 150) + song(track))
                cue += (f'FILE "{name}" BINARY\n  TRACK {track:02} AUDIO\n'
                        "    INDEX 00 00:00:00\n    INDEX 01 00:02:00\n")
    with open(os.path.join(folder, NAME + ".cue"), "w") as f:
        f.write(cue)


if __name__ == "__main__":
    main()
