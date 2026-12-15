#!/usr/bin/env python3
"""Draw the field guide's monochrome trail map. Pass the output PNG path."""

import struct
import sys
import zlib
from pathlib import Path


def draw_map():
    width, height = 480, 320
    rows = [bytearray(b"\xff" * (width // 8)) for _ in range(height)]

    def stroke(points, pen=3, dashed=False):
        distance = 0
        for (x, y), (end_x, end_y) in zip(points, points[1:]):
            dx, dy = end_x - x, end_y - y
            steps = max(abs(dx), abs(dy))
            for i in range(steps + 1):
                if dashed and (distance + i) % 16 >= 10:
                    continue
                left = x + (dx * i + steps // 2) // steps - pen // 2
                top = y + (dy * i + steps // 2) // steps - pen // 2
                for row in rows[top:top + pen]:
                    for col in range(left, left + pen):
                        row[col // 8] &= ~(128 >> (col % 8))
            distance += steps

    # The skyline and its shorter spurs use solid ink.
    stroke([(20, 166), (79, 116), (94, 120), (144, 61), (194, 113),
            (216, 104), (267, 39), (322, 105), (352, 83), (382, 118), (457, 152)])
    for spur in [[(144, 61), (136, 96), (114, 119)],
                 [(267, 39), (261, 73), (247, 91)],
                 [(352, 83), (345, 106), (330, 122)]]:
        stroke(spur, pen=2)

    # The dashed approach makes two switchbacks below the pass.
    stroke([(40, 283), (85, 262), (119, 264), (165, 239), (193, 234),
            (225, 213), (287, 197), (253, 189), (227, 192), (246, 173),
            (302, 152), (325, 134), (322, 105)], dashed=True)
    for x, y in [(85, 262), (225, 213), (302, 152)]:
        stroke([(x, y - 4), (x, y - 23)])
        stroke([(x - 3, y - 22), (x + 8, y - 22), (x + 11, y - 19),
                (x + 8, y - 16), (x - 3, y - 16), (x - 3, y - 22)], pen=2)

    def chunk(kind, data):
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))

    header = struct.pack(">IIBBBBB", width, height, 1, 0, 0, 0, 0)
    scanlines = b"".join(b"\0" + row for row in rows)
    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", header)
            + chunk(b"IDAT", zlib.compress(scanlines, 9)) + chunk(b"IEND", b""))


if __name__ == "__main__":
    Path(sys.argv[1]).write_bytes(draw_map())
