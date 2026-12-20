"""Check bounds for the read-only TGL backing inspector with synthetic headers."""
import struct
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools/physical/nga237-icl-render"))
from tgl_slot_layout import DRIVER_UUID, HEADER_SIZE, ResetLayout


def fixture():
    header = bytearray(HEADER_SIZE)
    struct.pack_into("<Q", header, 0x18, 2)
    struct.pack_into("<I", header, 0xBC, 0x200)
    struct.pack_into("<II", header, 0xC4, 0x1200, 0x20)
    struct.pack_into("<II", header, 0x88, 0x1240, 4)
    return header


class ResetLayoutTests(unittest.TestCase):
    def test_two_slots_and_adjacent_regions(self):
        layout = ResetLayout.inspect(fixture(), 0x1248, DRIVER_UUID)
        self.assertEqual(layout.slot_spans(0), [(0x200, 0x9FC), (0x1200, 0x1220), (0x1240, 0x1244)])
        self.assertEqual(layout.slot_spans(1), [(0x9FC, 0x11F8), (0x1220, 0x1240), (0x1244, 0x1248)])
        with self.assertRaisesRegex(ValueError, "slot index"):
            layout.slot_spans(2)

    def test_capacity_does_not_wrap(self):
        header = fixture()
        struct.pack_into("<Q", header, 0x18, (1 << 64) - 1)
        with self.assertRaisesRegex(ValueError, "exceeds"):
            ResetLayout.inspect(header, 0x1248, DRIVER_UUID)

    def test_rejects_overlapping_and_truncated_backings(self):
        with self.assertRaisesRegex(ValueError, "exceeds"):
            ResetLayout.inspect(fixture(), 0x1247, DRIVER_UUID)
        header = fixture()
        struct.pack_into("<I", header, 0x88, 0x123C)
        with self.assertRaisesRegex(ValueError, "regions overlap"):
            ResetLayout.inspect(header, 0x1248, DRIVER_UUID)
        struct.pack_into("<I", header, 0x88, HEADER_SIZE - 1)
        with self.assertRaisesRegex(ValueError, "overlaps the header"):
            ResetLayout.inspect(header, 0x1248, DRIVER_UUID)

    def test_rejects_icelake_identity_independently_of_bytes(self):
        with self.assertRaisesRegex(ValueError, "unreviewed"):
            ResetLayout.inspect(fixture(), 0x1248, "298157D9-63D0-37A4-8ED0-985F44C0B242")


if __name__ == "__main__":
    unittest.main()
