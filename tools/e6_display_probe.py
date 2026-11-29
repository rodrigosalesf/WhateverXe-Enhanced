#!/usr/bin/env python3
"""Read-only E6 evidence decoder and deterministic 16-bit RGB test patterns."""
import argparse
import json
from pathlib import Path
import plistlib
import struct
import sys
from xml.parsers.expat import ExpatError
import zlib

MAX_INPUT = 16 * 1024 * 1024
PROPERTIES = ("TGLPanelDepthLast", "TGLRetainedDepthLast", "WEXE6SpatialPlan")
MASK = 0xfc
SPATIAL6 = 0x50


def panel(edid):
    if (not isinstance(edid, bytes) or len(edid) < 128 or
            edid[:8] != b"\x00\xff\xff\xff\xff\xff\xff\x00" or sum(edid[:128]) % 256):
        return {"status": "invalid-base"}
    if edid[18:20] != b"\x01\x04" or not edid[20] & 0x80:
        return {"status": "unsupported-version-or-input"}
    code = (edid[20] >> 4) & 7
    manufacturer = int.from_bytes(edid[8:10], "big")
    letters = [(manufacturer >> shift) & 31 for shift in (10, 5, 0)]
    name = "".join(chr(64 + x) for x in letters) if all(1 <= x <= 26 for x in letters) else None
    return {"status": "advertised", "manufacturer": name,
            "product_code": int.from_bytes(edid[10:12], "little"),
            "interface_code": edid[20] & 15, "advertised_bpc": 4 + 2 * code if 0 < code < 7 else None,
            "physical_bpc": None, "frc": None}


def dither(value):
    if value == 0xffffffff:
        return {"status": "unavailable"}
    return {"status": "observed-word", "enabled": bool(value & 16),
            "target_code": (value >> 5) & 7, "type_code": (value >> 2) & 3,
            "spatial6_bits": value & MASK == SPATIAL6}


def decode(key, data):
    widths = {"TGLPanelDepthLast": (5, "Q"), "TGLRetainedDepthLast": (7, "I"),
              "WEXE6SpatialPlan": (6, "I")}
    count, fmt = widths[key]
    if not isinstance(data, bytes) or len(data) != struct.calcsize("<" + fmt * count):
        return {"status": "unsupported-layout"}
    words = struct.unpack("<" + fmt * count, data)
    if key == "TGLPanelDepthLast":
        ddi, maximum, encoding, before, after = words
        if ddi > 1 or maximum not in (0, 6, 8, 10, 12, 14, 16):
            return {"status": "unsupported-layout"}
        return {"status": "timing-observation", "ddi": ddi, "advertised_bpc": maximum or None,
                "encoding": encoding, "requested_mask": before, "selected_mask": after}
    if key == "WEXE6SpatialPlan":
        schema, ddi, maximum, code, before, after = words
        if (schema != 1 or ddi > 1 or maximum != 6 or code != 2 or
                before == 0xffffffff or before & 0x08000800 or
                after != ((before & ~MASK) | SPATIAL6)):
            return {"status": "unsupported-layout"}
        return {"status": "plan-only", "ddi": ddi, "before": dither(before), "after": dither(after)}
    ddi, pipe, link, before, after, msa_before, msa_after = words
    if ddi >= 9 or pipe >= 4:
        return {"status": "unsupported-layout"}
    return {"status": "retained-observation", "ddi": ddi, "pipe": pipe,
            "stream_code": (link >> 20) & 7, "before": dither(before), "after": dither(after),
            "msa_before_code": (msa_before >> 5) & 7, "msa_after_code": (msa_after >> 5) & 7}


def analyze(raw):
    if len(raw) > MAX_INPUT:
        raise ValueError("oversize plist")
    roots = plistlib.loads(raw)
    if not isinstance(roots, list):
        raise ValueError("expected ioreg list")
    found = {key: [] for key in PROPERTIES}
    panels = []
    stack = list(roots)
    seen = 0
    while stack:
        node = stack.pop()
        seen += 1
        if seen > 100000 or not isinstance(node, dict):
            raise ValueError("invalid registry tree")
        for key in PROPERTIES:
            if key in node:
                found[key].append(decode(key, node[key]))
        for key, value in node.items():
            if key == "IODisplayEDID" or key in ("TGLWEGPort0DDCBase", "TGLWEGPort1DDCBase"):
                panels.append({"property": key, **panel(value)})
        children = node.get("IORegistryEntryChildren", [])
        if not isinstance(children, list):
            raise ValueError("invalid children")
        stack.extend(children)
    return {"schema": 1, "panels": panels, "observations": found,
            "limitations": ["EDID describes advertised link depth, not native panel depth or FRC.",
                            "Records are conditional and may be stale; no atomic live hardware claim.",
                            "Plan-only is not proof of native consumption; absent records are unknown.",
                            "No serials, registry identities or raw EDID exported."]}


def chunk(kind, data):
    return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))


def pattern(width, height):
    if not 256 <= width <= 4096 or not 60 <= height <= 2160:
        raise ValueError("unsupported pattern size")
    rows = []
    for y in range(height):
        band = min(5, y * 6 // height)
        row = bytearray(b"\x00")
        for x in range(width):
            v = x * 65535 // (width - 1)
            dark = v // 8
            rgb = ((v, v, v), (dark, dark, dark), (v, 0, 0),
                   (0, v, 0), (0, 0, v), (dark, v // 3, v))[band]
            row.extend(struct.pack(">3H", *rgb))
        rows.append(row)
    return (b"\x89PNG\r\n\x1a\n" +
            chunk(b"IHDR", struct.pack(">2I5B", width, height, 16, 2, 0, 0, 0)) +
            chunk(b"sRGB", b"\x00") + chunk(b"IDAT", zlib.compress(b"".join(rows))) +
            chunk(b"IEND", b""))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    sub = parser.add_subparsers(dest="action", required=True)
    inspect = sub.add_parser("inspect")
    inspect.add_argument("snapshot", type=Path)
    generate = sub.add_parser("pattern")
    generate.add_argument("output", type=Path)
    generate.add_argument("--width", type=int, default=1920)
    generate.add_argument("--height", type=int, default=1080)
    args = parser.parse_args()
    try:
        if args.action == "inspect":
            with args.snapshot.open("rb") as stream:
                raw = stream.read(MAX_INPUT + 1)
            print(json.dumps(analyze(raw), indent=2))
        else:
            data = pattern(args.width, args.height)
            with args.output.open("xb") as stream:
                stream.write(data)
            print("Created 16-bit RGB sRGB input pattern; output precision is not certified.")
    except (OSError, ValueError, TypeError, OverflowError, RecursionError,
            ExpatError, plistlib.InvalidFileException) as error:
        parser.exit(2, f"Display probe stopped: {error}\n")


if __name__ == "__main__":
    sys.exit(main())
