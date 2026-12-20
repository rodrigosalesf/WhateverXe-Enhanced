#!/usr/bin/env python3
"""Exercise the compiler gate with an independently packed compute fixture."""
import struct
import json
import sys
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from tools.physical import nga231_translator, nga232_airp as airp


LIBRARIES = {"paths": [{"label": "Batch", "path": "./batch.metallib"}]}


def compute_fixture(enabled=True):
    blob = bytearray(96)
    struct.pack_into("<I4s", blob, 0, 20, b"AIRP")
    struct.pack_into("<6H", blob, 8, 12, 24, 8, 6, 7, 20)
    struct.pack_into("<i", blob, 20, 12)
    blob[26:28] = bytes((1, 2))
    struct.pack_into("<I", blob, 40, 12)
    struct.pack_into("<4H", blob, 44, 8, 12, 4, 8)
    struct.pack_into("<iII", blob, 52, 8, 32, 20)
    struct.pack_into("<8H", blob, 64, 16, 8, 0, 0, 0, 0, 0, 7)
    struct.pack_into("<i", blob, 80, 16)
    blob[87] = int(enabled)
    struct.pack_into("<I", blob, 88, 3)
    blob[92:96] = b"add\0"
    return bytes(blob)


class CompilerGate(unittest.TestCase):
    def test_pairs_decode_semantics_not_a_fixed_hash(self):
        for value in (False, True):
            receipt = airp.decode(compute_fixture(value))
            self.assertEqual(receipt["function"], "add")
            self.assertIs(receipt["icb"], value)
            self.assertFalse(receipt["width_multiple"])

    def test_bounds_and_invalid_boolean(self):
        valid = compute_fixture()
        for size in range(len(valid)):
            with self.subTest(size=size), self.assertRaises(airp.FormatError):
                airp.decode(valid[:size])
        for offset, data in ((0, b"\xff" * 4), (26, b"\x00"), (28, b"\x01"), (56, b"\xff" * 4), (87, b"\x02"),
                             (92, b"\xff"), (95, b"x")):
            with self.subTest(offset=offset), self.assertRaises(airp.FormatError):
                airp.decode(valid[:offset] + data + valid[offset + len(data):])

    def test_replay_submits_only_the_validated_bytes(self):
        for bit in (False, True):
            with self.subTest(icb=bit), tempfile.TemporaryDirectory() as folder:
                directory = Path(folder)
                request = directory / "comp.mtlp-json"
                stage = directory / "materialize-comp.icl"
                stage.mkdir()
                request.write_text(json.dumps({"libraries": LIBRARIES, "pipelines": {"compute_pipelines": [
                    {"compute_function": "alias:Batch#add", "support_indirect_command_buffers": True}
                ]}}))
                blob = compute_fixture(bit)
                (stage / "input.airp").write_bytes(blob)
                with patch.object(nga231_translator, "materialize", return_value={"result": "airp-identified"}), \
                     patch.object(nga231_translator, "run", return_value=(0, "")) as backend:
                    _, status, _ = nga231_translator.compile_validated(
                        directory, request, "icl", ["compiler"], directory / "output"
                    )
                self.assertEqual(status, 0 if bit else None)
                if bit:
                    backend.assert_called_once_with(
                        ["compiler", "-N", "verified.airp", "batch.metallib", "-o", str(directory / "output")], stage
                    )
                    self.assertEqual((stage / "verified.airp").read_bytes(), blob)
                else:
                    backend.assert_not_called()
                    self.assertFalse((stage / "verified.airp").exists())

    def test_expected_descriptor_must_match_before_compile(self):
        request = {"libraries": LIBRARIES, "pipelines": {"compute_pipelines": [
            {"compute_function": "alias:Batch#add", "support_indirect_command_buffers": True},
        ]}}
        airp.verify(compute_fixture(), request)
        with self.assertRaisesRegex(airp.FormatError, "icb"):
            airp.verify(compute_fixture(False), request)
        bad = {**request, "libraries": {"paths": [{"label": 17, "path": "./batch.metallib"}]}}
        with self.assertRaisesRegex(airp.FormatError, "invalid library label"):
            airp.verify(compute_fixture(), bad)
        bad = {"libraries": LIBRARIES, "pipelines": {"render_pipelines": [
            {"vertex_function": "alias:Batch#add"}
        ]}}
        with self.assertRaisesRegex(airp.FormatError, "pipeline stage mismatch"):
            airp.verify(compute_fixture(), bad)
        bad["pipelines"]["render_pipelines"][0]["color_attachments"] = {}
        with self.assertRaisesRegex(airp.FormatError, "unverified color attachment"):
            airp.properties(bad)
        desc = request["pipelines"]["compute_pipelines"][0]
        desc["linked_functions"] = {"functions": []}
        with self.assertRaisesRegex(airp.FormatError, "unverified compute"):
            airp.verify(compute_fixture(), request)
        del desc["linked_functions"]
        desc["compute_function"] = "alias:Unverified#add"
        with self.assertRaisesRegex(airp.FormatError, "different library"):
            airp.verify(compute_fixture(), request)
        desc["compute_function"] = "alias:Batch#different"
        with self.assertRaisesRegex(airp.FormatError, "function"):
            airp.verify(compute_fixture(), request)


if __name__ == "__main__":
    unittest.main()
