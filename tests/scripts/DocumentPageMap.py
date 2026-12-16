#!/usr/bin/env python3
"""Regenerate the field guide map and compare its pixels with the shipped asset."""

import struct
import subprocess
import sys
import tempfile
import zlib
from pathlib import Path


def pixels(png):
    """Return the header fields and the inflated scanlines; deflate output may differ by zlib build."""
    assert png[:8] == b"\x89PNG\r\n\x1a\n", "not a PNG"
    header, data, at = None, b"", 8
    while at < len(png):
        length, kind = struct.unpack(">I4s", png[at:at + 8])
        body = png[at + 8:at + 8 + length]
        if kind == b"IHDR":
            header = body
        elif kind == b"IDAT":
            data += body
        at += 12 + length
    return header, zlib.decompress(data)


if __name__ == "__main__":
    guide = Path(sys.argv[1])
    with tempfile.TemporaryDirectory() as work:
        output = Path(work) / "map.png"
        subprocess.run([sys.executable, guide / "tools/draw_map.py", output], check=True)
        if pixels(output.read_bytes()) != pixels((guide / "assets/map.png").read_bytes()):
            sys.exit("Regenerated map differs from DocumentPage/assets/map.png")
