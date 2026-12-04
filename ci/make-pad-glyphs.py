#!/usr/bin/env python3
# Copyright (c) 2026 the OpenSpades contributors
#
# This file is part of OpenSpades.
#
# OpenSpades is free software: you can redistribute it and/or modify
# it under the terms of the GNU General Public License as published by
# the Free Software Foundation, either version 3 of the License, or
# (at your option) any later version.
#
# Original geometric marks for the handheld prompt bar. Not a copy of
# any console maker's button art. Letters are drawn by the game font.

"""Write Resources/Gfx/UI/PadGlyphs.png: circle, capsule, d-pad. White RGB, alpha coverage."""

import struct
import zlib
from pathlib import Path


CELL = 64
COLS = 3


def coverage_circle(cx, cy, r, x, y):
    hit = 0
    for sy in range(4):
        for sx in range(4):
            px = x + (sx + 0.5) / 4.0
            py = y + (sy + 0.5) / 4.0
            if (px - cx) ** 2 + (py - cy) ** 2 <= r * r:
                hit += 1
    return hit / 16.0


def coverage_capsule(x, y):
    # Horizontal pill inset so linear filtering does not touch the next cell.
    cy = 32.0
    r = 16.0
    left = 14.0
    right = 50.0
    hit = 0
    for sy in range(4):
        for sx in range(4):
            px = x + (sx + 0.5) / 4.0
            py = y + (sy + 0.5) / 4.0
            if left <= px <= right and abs(py - cy) <= r:
                hit += 1
            elif (px - left) ** 2 + (py - cy) ** 2 <= r * r:
                hit += 1
            elif (px - right) ** 2 + (py - cy) ** 2 <= r * r:
                hit += 1
    return hit / 16.0


def coverage_dpad(x, y):
    cx = cy = 32.0
    arm = 22.0
    thick = 7.0
    hit = 0
    for sy in range(4):
        for sx in range(4):
            px = x + (sx + 0.5) / 4.0
            py = y + (sy + 0.5) / 4.0
            dx = abs(px - cx)
            dy = abs(py - cy)
            if (dx <= thick and dy <= arm) or (dy <= thick and dx <= arm):
                hit += 1
    return hit / 16.0


def cell_alpha(col, x, y):
    if col == 0:
        return coverage_circle(32.0, 32.0, 24.0, x, y)
    if col == 1:
        return coverage_capsule(x, y)
    return coverage_dpad(x, y)


def write_png(path, width, height, rgba):
    def chunk(tag, data):
        return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", zlib.crc32(tag + data) & 0xFFFFFFFF)

    raw = b"".join(b"\x00" + rgba[y * width * 4 : (y + 1) * width * 4] for y in range(height))
    png = b"\x89PNG\r\n\x1a\n"
    png += chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 6, 0, 0, 0))
    png += chunk(b"IDAT", zlib.compress(raw, 9))
    png += chunk(b"IEND", b"")
    path.write_bytes(png)


def main():
    width = CELL * COLS
    height = CELL
    buf = bytearray(width * height * 4)
    for col in range(COLS):
        for y in range(CELL):
            for x in range(CELL):
                a = int(round(cell_alpha(col, x, y) * 255))
                i = ((y * width) + col * CELL + x) * 4
                buf[i : i + 4] = bytes((255, 255, 255, a))
    out = Path(__file__).resolve().parents[1] / "Resources" / "Gfx" / "UI" / "PadGlyphs.png"
    write_png(out, width, height, bytes(buf))
    print("wrote %s (%d bytes)" % (out, out.stat().st_size))


if __name__ == "__main__":
    main()
