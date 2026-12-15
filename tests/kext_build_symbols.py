#!/usr/bin/env python3
"""Verify the builder's lifecycle and forbidden-import checks without Xcode."""
import fcntl
import json
from pathlib import Path
import plistlib
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import build
from build import check_kext_symbols, source_revision

MODULE_INFO = "00001000 D _kmod_info\n"
ENTRY_POINTS = "00002000 T __realmain\n00003000 T __start\n"
PLUGIN = Path("/output/WhateverXe")
COMPAT = Path("/output/AppleIntelTGLCompat")


class BuildSymbolsTests(unittest.TestCase):
    def test_exported_compile_commands_keep_the_kernel_abi_and_source_receipt(self):
        revision = '1234567890abcdef1234567890abcdef12345678'
        sdk, lilu, out = Path('/sdk'), Path('/lilu'), Path('/output')
        for release in (False, True):
            targets = list(build.compile_targets(sdk, lilu, out, release, revision=revision))
            self.assertEqual([(name, version) for name, version, _ in targets],
                             [('WhateverXe', '0.9.0'), ('AppleIntelTGLCompat', '0.8.1')])
            for name, _, commands in targets:
                for source, obj, command in commands:
                    self.assertEqual(command[:2], ['/usr/bin/xcrun', 'clang++'])
                    self.assertEqual(command[-4:], ['-c', source, '-o', obj])
                    for flag in ('-fapple-kext', '-fno-stack-protector', '-fno-builtin',
                                 '-mno-red-zone', '-fstack-usage', '-nostdinc'):
                        self.assertIn(flag, command)
                    self.assertEqual('-DDEBUG=1' in command, not release)
                    self.assertEqual('-mkernel' in command, name == 'AppleIntelTGLCompat')
                    self.assertIn('-mmacosx-version-min='+('10.6' if name == 'WhateverXe' else '10.15'), command)
                    self.assertEqual('-DWEX_GIT_REVISION="'+revision+'"' in command,
                                     name == 'WhateverXe' and source.name == 'kern_start.cpp')

    def test_revision_is_specific_to_clean_driver_sources(self):
        with tempfile.TemporaryDirectory() as temporary:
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


class BuildReceiptTests(unittest.TestCase):
    def test_failed_rebuild_invalidates_only_its_completion_receipt(self):
        for analyze in (False, True):
            with self.subTest(analyze=analyze), tempfile.TemporaryDirectory() as directory:
                output = Path(directory)
                active, other = "build-manifest.json", "analysis-summary.json"
                if analyze:
                    active, other = other, active
                for name in (active, other):
                    (output / name).write_text("{}")
                argv = ["build.py", "--output", str(output)]
                if analyze:
                    argv.append("--analyze-only")
                with patch.object(sys, "argv", argv), patch.object(
                    build, "run", side_effect=subprocess.CalledProcessError(1, "clang++")
                ), self.assertRaises(subprocess.CalledProcessError):
                    build.main()
                self.assertFalse((output / active).exists())
                self.assertEqual((output / other).read_text(), "{}")

    def test_concurrent_writer_cannot_invalidate_a_running_build_receipt(self):
        with tempfile.TemporaryDirectory() as directory:
            output = Path(directory)
            marker = output / "build-manifest.json"
            marker.write_text("{}")
            argv = ["build.py", "--output", str(output)]
            with (output / ".build.lock").open("a") as lock:
                fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
                with patch.object(sys, "argv", argv), patch.object(build, "run") as run:
                    with self.assertRaisesRegex(RuntimeError, "in use"):
                        build.main()
                    run.assert_not_called()
            self.assertEqual(marker.read_text(), "{}")

    def test_successful_analysis_publishes_complete_receipt_and_can_retry(self):
        def run(command):
            output = Path(command[command.index("-o") + 1])
            output.write_bytes(plistlib.dumps({"diagnostics": [{"description": "fixture"}]}))

        with tempfile.TemporaryDirectory() as directory:
            output = Path(directory)
            argv = ["build.py", "--analyze-only", "--output", str(output)]
            with patch.object(sys, "argv", argv), patch.object(build, "run", side_effect=run):
                build.main()
                build.main()
            report = output / "analysis-summary.json"
            self.assertEqual(json.loads(report.read_text()),
                             {"kern_xe.cpp": 1, "kern_host.cpp": 1, "kern_start.cpp": 1})
            self.assertEqual(list(output.glob(".build-receipt-*")), [])


if __name__ == "__main__":
    unittest.main()
