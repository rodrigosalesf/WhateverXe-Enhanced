"""Synthetic fileset with absolute collection offsets and a zero-fill section."""
import struct
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from kc_inventory import inspect


def header(kind, commands, cpu=0x01000007):
    return struct.pack("<8I", 0xFEEDFACF, cpu, 3, kind, len(commands),
                       sum(map(len, commands)), 0, 0) + b"".join(commands)


def collection(*, child_offset=256, section_offset=640, cpu=0x01000007,
               identifier=b"com.apple.iokit.IOGPUFamily\0", symbols=False):
    size = (32 + len(identifier) + 7) & ~7
    entry = struct.pack("<IIQQII", 0x80000035, size, 0x1000, child_offset, 32, 0)
    root = header(12, [entry + identifier.ljust(size - 32, b"x")])
    seg = struct.pack("<II16s4Q4I", 0x19, 232, b"__TEXT", 0x1000, 0x200,
                      640, 16, 5, 5, 2, 0)
    text = struct.pack("<16s16s2Q8I", b"__text", b"__TEXT", 0x1000, 16,
                       section_offset, 0, 0, 0, 0x80000400, 0, 0, 0)
    bss = struct.pack("<16s16s2Q8I", b"__bss", b"__TEXT", 0x1010, 16,
                      0, 0, 0, 0, 1, 0, 0, 0)
    commands = [seg + text + bss]
    tail = bytes(16)
    if symbols:
        names = b"\0_kmod_info\0"
        commands.append(struct.pack("<6I", 2, 24, 656, 1, 672, len(names)))
        tail += struct.pack("<IBBHQ", 1, 0x0F, 2, 0, 0x1010) + names
    return root.ljust(256, b"\0") + header(11, commands, cpu).ljust(384, b"\0") + tail


class FilesetTest(unittest.TestCase):
    def test_absolute_offsets_and_zero_fill(self):
        inventory = inspect(collection(), ["com.apple.iokit.IOGPUFamily"])
        member, = inventory["entries"]
        self.assertEqual(member["offset"], 256)
        text, zero_fill = member["segments"][0]["sections"]
        self.assertEqual((text["name"], text["offset"], text["size"]), ("__text", 640, 16))
        self.assertIsNone(zero_fill["offset"])

    def test_symbol_lookup_uses_exact_spelling_and_preserves_section(self):
        member, = inspect(collection(symbols=True), symbols=["_kmod_info", "kmod_info"])["entries"]
        match, = member["symbols"]["_kmod_info"]
        self.assertEqual((match["type"], match["section"], match["value"]), (0x0F, 2, 0x1010))
        self.assertEqual(member["symbols"]["kmod_info"], [])

    def test_symbol_lookup_never_reads_outside_string_table(self):
        data = bytearray(collection(symbols=True))
        data[-1] = ord("X")
        with self.assertRaisesRegex(ValueError, "symbol name"):
            inspect(data, symbols=["_kmod_info"])

    def test_rejects_bad_entries(self):
        for data in (collection(child_offset=655), collection(section_offset=641),
                     collection(cpu=0x0100000C), collection(identifier=b"unterminated"),
                     collection()[:300]):
            with self.subTest(data=data[:100]), self.assertRaises(ValueError):
                inspect(data)

    def test_missing_explicit_identifier_fails(self):
        with self.assertRaisesRegex(ValueError, "missing"):
            inspect(collection(), ["com.apple.iokit.IOSurface"])

    def test_rejects_incorrect_count_and_trailing_command_bytes(self):
        for offset, value in [(16, 0), (16, 0xffffffff), (36, 0)]:
            data = bytearray(collection())
            struct.pack_into("<I", data, offset, value)
            with self.assertRaises(ValueError):
                inspect(data)


if __name__ == "__main__":
    unittest.main()
