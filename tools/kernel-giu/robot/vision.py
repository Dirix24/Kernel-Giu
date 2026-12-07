#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-only
"""Recognize bright synthetic markers and report an obstacle observation."""
from pathlib import Path
import argparse

WIDTH = 16
HEIGHT = 16
HEADER = b"P5\n16 16\n255\n"


def observe(frame):
    if not frame.startswith(HEADER) or len(frame) != len(HEADER) + WIDTH * HEIGHT:
        raise ValueError("expected an 8-bit, 16x16 binary PGM frame")
    pixels = frame[len(HEADER):]
    for y in range(HEIGHT - 2):
        for x in range(WIDTH - 2):
            if all(pixels[(y + dy) * WIDTH + x + dx] >= 220
                   for dy in range(3) for dx in range(3)):
                return "obstacle"
    return "clear"


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("frame", nargs="?", type=Path)
    args = parser.parse_args()
    if args.frame:
        with args.frame.open("rb") as stream:
            frame = stream.read(len(HEADER) + WIDTH * HEIGHT + 1)
        try:
            print(observe(frame))
        except ValueError as error:
            parser.error(str(error))
        return
    pixels = bytearray(WIDTH * HEIGHT)
    pixels[0] = 255
    assert observe(HEADER + pixels) == "clear"
    for y in range(4, 7):
        pixels[y * WIDTH + 8:y * WIDTH + 11] = b"\xff" * 3
    assert observe(HEADER + pixels) == "obstacle"
    try:
        observe(HEADER + pixels[:-1])
    except ValueError:
        print("GIU VISION PASS clean noise marker truncated-frame")
    else:
        raise RuntimeError("truncated frame accepted")


if __name__ == "__main__":
    main()
