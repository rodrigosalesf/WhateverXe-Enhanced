#!/usr/bin/env python3
"""Verify the builder's lifecycle and forbidden-import checks without Xcode."""
from pathlib import Path
import subprocess
import sys
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from build import check_kext_symbols, source_revision

MODULE_INFO = "00001000 D _kmod_info\n"
ENTRY_POINTS = "00002000 T __realmain\n00003000 T __start\n"
PLUGIN = Path("/output/WhateverXe")
COMPAT = Path("/output/AppleIntelTGLCompat")


class BuildSymbolsTests(unittest.TestCase):
    def test_revision_is_specific_to_clean_driver_sources(self):
        with TemporaryDirectory() as temporary:
            root = Path(temporary)
            driver = root / "WhateverXe"
            driver.mkdir()
            source = driver / "kern_start.cpp"
            source.write_text("fixture\n")

            def git(*args):
                return subprocess.check_output(["git", *args], cwd=root, stderr=subprocess.DEVNULL, text=True)

            git("init")
            git("add", "WhateverXe")
            git("-c", "user.name=Fixture", "-c", "user.email=fixture@example.invalid", "-c", "commit.gpgsign=false",
                "commit", "-m", "Fixture")
            revision = git("rev-parse", "HEAD").strip()
            self.assertEqual(source_revision(root), revision)
            self.assertIsNone(source_revision(driver))

            (root / "notes").write_text("Outside driver sources\n")
            self.assertEqual(source_revision(root), revision)
            untracked = driver / "untracked.cpp"
            untracked.touch()
            self.assertIsNone(source_revision(root))
            untracked.unlink()
            source.write_text("Dirty driver sources\n")
            self.assertIsNone(source_revision(root))

    def test_valid_builds_use_system_nm(self):
        with patch("build.subprocess.check_output", side_effect=[MODULE_INFO, MODULE_INFO + ENTRY_POINTS, ""]) as nm:
            check_kext_symbols(COMPAT)
            check_kext_symbols(PLUGIN)
        self.assertEqual(
            [call.args[0] for call in nm.call_args_list],
            [
                ["/usr/bin/xcrun", "nm", str(COMPAT)],
                ["/usr/bin/xcrun", "nm", str(PLUGIN)],
                ["/usr/bin/xcrun", "nm", "-u", str(PLUGIN)],
            ],
        )

    def test_missing_or_prefix_matched_lifecycle_metadata_rejects_either_bundle(self):
        for bundle in (COMPAT, PLUGIN):
            with self.subTest(bundle=bundle), patch(
                "build.subprocess.check_output", return_value="00001000 D _kmod_info_backup\n"
            ):
                with self.assertRaisesRegex(ValueError, "lifecycle metadata"):
                    check_kext_symbols(bundle)

    def test_plugin_requires_both_entry_points(self):
        for remaining in (
            "00002000 T __realmain\n",
            "00003000 T __start\n",
            "00002000 T __realmain\n                 U __start\n",
        ):
            with self.subTest(remaining=remaining), patch(
                "build.subprocess.check_output", return_value=MODULE_INFO + remaining,
            ):
                with self.assertRaisesRegex(ValueError, "entry points"):
                    check_kext_symbols(PLUGIN)

    def test_plugin_rejects_each_forbidden_import(self):
        for symbol in ("___chkstk_darwin", "___memcpy_chk", "___memmove_chk", "DispatchE5IORPC",
                       "__ZN2XE1fEv", "__ZN6XeHost1fEv", "__ZN11DVMTCalcFix1fEv"):
            with self.subTest(symbol=symbol), patch(
                "build.subprocess.check_output", side_effect=[MODULE_INFO + ENTRY_POINTS, symbol],
            ):
                with self.assertRaisesRegex(ValueError, "imported|unresolved"):
                    check_kext_symbols(PLUGIN)


if __name__ == "__main__":
    unittest.main()
