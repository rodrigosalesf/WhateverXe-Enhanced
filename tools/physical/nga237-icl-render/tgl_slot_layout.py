#!/usr/bin/env python3
"""Inspect the CPU reset spans of a captured TGL render ICB backing.

This models the reviewed constructor and nop() of the exact TGL image.
It does not initialize a header or validate GPU execution.
"""

import argparse
from dataclasses import dataclass
import json
from pathlib import Path
import struct

DRIVER_UUID = "2B849E57-AC6A-3216-A67B-38E080603585"
HEADER_SIZE = 0x120


@dataclass(frozen=True)
class Region:
    offset: int
    stride: int

    def span(self, slot):
        start = self.offset + slot * self.stride
        return start, start + self.stride


@dataclass(frozen=True)
class ResetLayout:
    capacity: int
    regions: tuple[Region, Region, Region]

    @classmethod
    def inspect(cls, header, backing_size, driver_uuid):
        if driver_uuid.upper() != DRIVER_UUID:
            raise ValueError("unreviewed TGL image")
        if len(header) != HEADER_SIZE or backing_size < HEADER_SIZE:
            raise ValueError("incomplete render header")
        capacity, = struct.unpack_from("<Q", header, 0x18)
        if not capacity:
            raise ValueError("empty render backing")
        # Offsets and strides read by IGAccelIndirectRenderCommandEncoder.
        primary = Region(struct.unpack_from("<I", header, 0xBC)[0], 0x7FC)
        secondary = Region(*struct.unpack_from("<II", header, 0xC4))
        tertiary = Region(*struct.unpack_from("<II", header, 0x88))
        regions = (primary, secondary, tertiary)
        extents = []
        for region in regions:
            end = region.span(capacity - 1)[1]
            if end > backing_size:
                raise ValueError("slot range exceeds the backing")
            if region.stride:
                if region.offset < HEADER_SIZE:
                    raise ValueError("slot overlaps the header")
                extents.append((region.offset, end))
        extents.sort()
        if any(left[1] > right[0] for left, right in zip(extents, extents[1:])):
            raise ValueError("slot regions overlap")
        return cls(capacity, regions)

    def slot_spans(self, slot):
        if not 0 <= slot < self.capacity:
            raise ValueError("slot index outside the backing")
        return [region.span(slot) for region in self.regions]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("capture", type=Path, help="offline copy of a complete backing allocation")
    parser.add_argument("--driver-uuid", required=True)
    parser.add_argument("--slot", type=int, default=0)
    args = parser.parse_args()
    try:
        with args.capture.open("rb") as stream:
            header = stream.read(HEADER_SIZE)
            size = stream.seek(0, 2)
        layout = ResetLayout.inspect(header, size, args.driver_uuid)
        print(json.dumps({"capacity": layout.capacity, "slot": args.slot,
                          "reset_spans": layout.slot_spans(args.slot)}))
    except (OSError, ValueError) as error:
        parser.exit(2, f"{error}\n")


if __name__ == "__main__":
    main()
