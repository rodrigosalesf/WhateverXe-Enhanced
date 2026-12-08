#!/usr/bin/env python3
"""Exercise the package entry point with a synthetic build and local tool output."""
import hashlib
import json
from pathlib import Path
import plistlib
import sys
import tempfile
import unittest
from contextlib import redirect_stdout
from io import StringIO
from unittest.mock import patch
from zipfile import ZipFile

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import package


class PackageTests(unittest.TestCase):
    def setUp(self):
        temporary = tempfile.TemporaryDirectory()
        self.addCleanup(temporary.cleanup)
        self.root = Path(temporary.name)
        self.build = self.root / "build"
        self.output = self.root / "output"
        self.bundle = self.build / "WhateverXe.kext/Contents"
        self.exe = self.bundle / "MacOS/WhateverXe"
        self.exe.parent.mkdir(parents=True)
        self.exe.write_bytes(b"test executable")
        self.info = {
            "CFBundleIdentifier": "org.b00t0x.WhateverXe",
            "CFBundleVersion": "0.8.7",
        }
        (self.bundle / "Info.plist").write_bytes(plistlib.dumps(self.info))
        self.manifest = {
            "version": "0.8.7",
            "configuration": "DEBUG",
            "sha256": hashlib.sha256(self.exe.read_bytes()).hexdigest(),
        }
        symbols = self.build / "WhateverXe.kext.dSYM/Contents/Resources"
        dwarf = symbols / "DWARF/WhateverXe"
        dwarf.parent.mkdir(parents=True)
        dwarf.write_bytes(b"test debug symbols")
        reloc = symbols / "Relocations/WhateverXe.yml"
        reloc.parent.mkdir()
        reloc.write_text("binary-path: '/Users/build-machine/WhateverXe'\n")

    def package(self, *, tag="", uuid_matches=True):
        (self.build / "build-manifest.json").write_text(json.dumps({"WhateverXe": self.manifest}))
        args = ["package.py", "--build", str(self.build), "--output", str(self.output),
                "--configuration", "DEBUG", "--tag", tag]
        def tool_output(_xcrun, command, option, target):
            if command == "lipo":
                return "x86_64"
            if command == "strip":
                return ""
            if option == "--debug-info":
                return "DW_TAG_compile_unit"
            if uuid_matches or not str(target).endswith(".dSYM"):
                return "UUID: AAAAAAAA-AAAA (x86_64)"
            return "UUID: BBBBBBBB-BBBB (x86_64)"

        with patch.object(sys, "argv", args), patch("package.run", side_effect=tool_output):
            package.main()

    def test_packaging_sanitizes_relocation_and_delivers_both_roots(self):
        self.package(tag="v0.8.7")
        with ZipFile(self.output / "WhateverXe-0.8.7-DEBUG.zip") as archive:
            self.assertEqual({name.split("/")[0] for name in archive.namelist()},
                             {"WhateverXe.kext", "WhateverXe.kext.dSYM"})
            reloc = archive.read("WhateverXe.kext.dSYM/Contents/Resources/Relocations/WhateverXe.yml")
            self.assertEqual(reloc, b"binary-path: 'WhateverXe.kext/Contents/MacOS/WhateverXe'\n")

    def test_wrong_digest_rejects_before_publishing(self):
        self.manifest["sha256"] = "0" * 64
        with self.assertRaisesRegex(ValueError, "manifest"):
            self.package()
        self.assertFalse(self.output.exists())

    def test_changed_build_inputs_preserve_existing_archive(self):
        self.output.mkdir()
        archive = self.output / "WhateverXe-0.8.7-DEBUG.zip"
        archive.write_bytes(b"prior archive")
        copytree = package.shutil.copytree
        replacements = {
            "Contents/MacOS/WhateverXe": b"replacement build executable",
            "Contents/Info.plist": plistlib.dumps(dict(self.info, CFBundleVersion="0.8.8")),
        }
        for member, data in replacements.items():
            with self.subTest(member=member):
                def copy_changed_input(source, destination, *args, member=member, data=data, **kwargs):
                    copied = copytree(source, destination, *args, **kwargs)
                    if source == self.bundle.parent.resolve():
                        (destination / member).write_bytes(data)
                    return copied

                with patch("package.shutil.copytree", side_effect=copy_changed_input):
                    with self.assertRaisesRegex(ValueError, "manifest mismatch"):
                        self.package()
                self.assertEqual(archive.read_bytes(), b"prior archive")

    def test_reports_digest_of_archive_that_this_invocation_published(self):
        replace = Path.replace
        published = []

        def replace_then_publish_again(staged, destination):
            replaced = replace(staged, destination)
            published.append(replaced.read_bytes())
            next_archive = destination.with_suffix(".next")
            next_archive.write_bytes(b"another invocation's archive")
            replace(next_archive, destination)
            return replaced

        report = StringIO()
        with patch.object(Path, "replace", replace_then_publish_again), redirect_stdout(report):
            self.package()
        self.assertEqual(len(published), 1)
        self.assertEqual(json.loads(report.getvalue())["sha256"], hashlib.sha256(published[0]).hexdigest())

    def test_incompatible_tag_rejects_before_publishing(self):
        with self.assertRaisesRegex(ValueError, "tag/version"):
            self.package(tag="v0.8.6")
        self.assertFalse(self.output.exists())

    def test_invalid_symbols_preserve_existing_archive(self):
        self.output.mkdir()
        archive = self.output / "WhateverXe-0.8.7-DEBUG.zip"
        archive.write_bytes(b"prior archive")
        with self.assertRaisesRegex(ValueError, "UUID"):
            self.package(uuid_matches=False)
        self.assertEqual(archive.read_bytes(), b"prior archive")

    def test_write_failure_after_first_member_preserves_existing_archive(self):
        self.output.mkdir()
        archive = self.output / "WhateverXe-0.8.7-DEBUG.zip"
        original = b"prior archive"
        archive.write_bytes(original)
        write_member = ZipFile.write
        written = []

        def write_then_fail(staged_zip, path, name):
            if written:
                raise OSError("injected ZIP write failure")
            write_member(staged_zip, path, name)
            written.append(name)

        with patch.object(ZipFile, "write", write_then_fail):
            with self.assertRaisesRegex(OSError, "injected ZIP write failure"):
                self.package()
        self.assertEqual(len(written), 1)
        self.assertEqual(archive.read_bytes(), original)
        self.assertEqual(list(self.output.iterdir()), [archive])

    def test_packaging_rejects_a_source_symlink(self):
        (self.bundle / "alias").symlink_to(self.exe)
        with self.assertRaisesRegex(ValueError, "symlink"):
            self.package()
        self.assertFalse(list(self.output.glob("*.zip")))


if __name__ == "__main__":
    unittest.main()
