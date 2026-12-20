"""Synthetic fileset with absolute collection offsets and a zero-fill section."""
import struct
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from kc_inventory import attach_vtables, inspect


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


def with_fixups(*, chain_next=8, cache_level=1, second_start=0xffff, pointer_format=11):
    data = bytearray(collection(symbols=True))
    # One segment, one 4 KiB page; the synthetic segment has 16 file bytes.
    starts = struct.pack("<II", 1, 8)
    page_starts = struct.pack("<IHHQIHH", 24, 4096, pointer_format, 0, 0, 1, 0)
    if second_start != 0xffff:
        page_starts = struct.pack("<IHHQIHHH", 26, 4096, pointer_format, 0, 0, 1,
                                  0x8001, second_start)
    payload = struct.pack("<7I", 0, 28, 0, 0, 0, 1, 0) + starts + page_starts
    fixup_pos = len(data)
    member_cmd_size, = struct.unpack_from("<I", data, 276)
    struct.pack_into("<II", data, 272, 3, member_cmd_size + 16)
    struct.pack_into("<4I", data, 288 + member_cmd_size,
                     0x80000034, 16, fixup_pos, len(payload))
    struct.pack_into("<QQ", data, 640, 0x58 | cache_level << 30 | chain_next << 51,
                     0x20 | 2 << 30)
    return data + payload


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

    def test_maps_code_and_decodes_collection_relative_fixups(self):
        member, = inspect(with_fixups(), cache_level=1)["entries"]
        first, second = member["fixup_chains"]["pointers"]
        self.assertEqual((first["file_offset"], first["address"], first["target_address"]),
                         (640, 0x1000, 0x58))
        self.assertEqual((second["file_offset"], second["target_cache_level"]), (648, 2))
        self.assertIsNone(second["target_address"])

    def test_format_eight_uses_four_byte_stride(self):
        member, = inspect(with_fixups(chain_next=2, pointer_format=8), cache_level=1)["entries"]
        self.assertEqual(member["fixup_chains"]["formats"], [8])
        self.assertEqual([p["file_offset"] for p in member["fixup_chains"]["pointers"]], [640, 648])

    def test_collection_root_owns_selected_vtable_fixups(self):
        data = with_fixups()
        root_size, = struct.unpack_from("<I", data, 20)
        member_size, = struct.unpack_from("<I", data, 276)
        member_fixups = 288 + member_size - 16
        root_segment = struct.pack("<II16s4Q4I", 0x19, 72, b"__TEXT",
                                   0x1000, 0x200, 640, 16, 5, 5, 0, 0)
        root_end = 32 + root_size
        data[root_end:root_end + 88] = root_segment + data[member_fixups:member_fixups + 16]
        struct.pack_into("<II", data, 16, 3, root_size + 88)
        struct.pack_into("<II", data, 272, 2, member_size - 16)
        struct.pack_into("<IBBHQ", data, 656, 1, 0x0F, 1, 0, 0x1000)
        data[672:684] = b"\0__ZTV1A\0".ljust(12, b"\0")
        member, = inspect(data, symbols=["__ZTV1A"], cache_level=1, vtable_slots=2)["entries"]
        slots = member["symbols"]["__ZTV1A"][0]["vtable_slots"]
        self.assertEqual(slots[0]["target_address"], 0x1058)
        self.assertEqual(slots[1]["target_cache_level"], 2)
        self.assertNotIn("fixup_chains", member)

    def test_named_vtable_stops_at_next_definition(self):
        record = {
            "symtab": {"offset": 0, "count": 2},
            "segments": [{"sections": [{"address": 0x1000, "offset": 512, "size": 32}]}],
            "symbols": {"__ZTV1A": [{"section": 1, "value": 0x1000, "file_offset": 512}]},
        }
        data = struct.pack("<IBBHQIBBHQ", 1, 0x0F, 1, 0, 0x1000,
                           2, 0x0E, 1, 0, 0x1010)
        pointers = {512: {"value": 5}, 520: {"value": 6}, 528: {"value": 7}}
        attach_vtables(data, record, pointers, 16)
        self.assertEqual(record["symbols"]["__ZTV1A"][0]["vtable_slots"],
                         {0: {"value": 5}, 1: {"value": 6}})

    def test_chain_rejects_out_of_segment_and_unterminated_overflow(self):
        for image in (with_fixups(chain_next=16), with_fixups(second_start=0)):
            with self.assertRaises(ValueError):
                inspect(image, cache_level=1)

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
