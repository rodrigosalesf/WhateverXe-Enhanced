#!/usr/bin/env python3
"""Exercise the actual report consumer with modeled macOS command replies."""

import argparse
import json
from pathlib import Path
import plistlib
import struct
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))

import checked_exec
import gpe_diagnostic as probe

HEADER = b"*** Sampled system activity (Sat Dec 19 00:00:00 2026 -0300) (1000.20ms elapsed) ***\n"
PACKAGE = b"Intel energy model derived package power (CPUs+GT+SA): %sW\n"
COMMAND = (
    "/usr/bin/sudo",
    "-n",
    "/usr/bin/powermetrics",
    "--samplers",
    "cpu_power",
    "-i",
    "1000",
    "-n",
    "60",
)
BUILD = ("/usr/bin/sw_vers", "-buildVersion")
SOURCE = ("/usr/bin/pmset", "-g", "batt")
ACCELERATOR = ("/usr/sbin/ioreg", "-a", "-r", "-d", "1", "-c", "IOAccelerator")
KEYS = (
    "TGLCSB12Live",
    "TGLPowerSample",
    "N97GTPowerSample",
    "TGLRecoveryLive",
    "WEXEnhancedNoCCSConfigured",
    "WEXEnhancedPhysicalPCI",
    "N97FBDMCPolicy",
)


class DiagnosticTests(unittest.TestCase):
    def test_complete_windows_and_summary(self):
        sample = (
            HEADER
            + PACKAGE % b"4"
            + b"Package 0 C-state residency: 76.12% (C6: 1.89% C10: 0.00% )\n"
        )
        report = probe.analyze_power(sample * 30 + (HEADER + PACKAGE % b"6") * 30)
        self.assertEqual(report["status"], "complete")
        summary = report["package_summary"]
        self.assertAlmostEqual(summary.pop("duration_weighted_mean_w"), 5)
        self.assertAlmostEqual(summary.pop("reported_elapsed_ms"), 60012)
        self.assertEqual(
            summary,
            {
                "count": 60,
                "median_w": 5,
                "mean_w": 5,
                "population_sd_w": 1,
                "min_w": 4,
                "max_w": 6,
            },
        )
        self.assertEqual(report["windows"][0]["package_c10_percent"], 0)
        self.assertEqual(report["windows"][0]["package_c6_percent"], 1.89)
        self.assertEqual(report["windows"][0]["elapsed_ms"], 1000.2)
        self.assertNotIn("package_c10_percent", report["windows"][-1])

    def test_actual_interval_weight_and_legacy_activity_labels(self):
        report = probe.analyze_power(
            HEADER.replace(b"1000.20", b"500")
            + PACKAGE % b"3"
            + b"GPU Active: 12.0%\n"
            + HEADER.replace(b"1000.20", b"1500")
            + PACKAGE % b"7"
            + b"Cores Active: 15.2%\n"
        )
        self.assertEqual(report["package_summary"]["mean_w"], 5)
        self.assertEqual(report["package_summary"]["duration_weighted_mean_w"], 6)
        self.assertEqual(report["windows"][0]["gpu_active_percent"], 12)
        self.assertEqual(report["windows"][1]["cores_active_percent"], 15.2)

    def test_partial_and_ambiguous_windows(self):
        report = probe.analyze_power(
            PACKAGE % b"99"
            + HEADER
            + b"Package Power: 5000 mW\n"
            + HEADER
            + PACKAGE % b"0"
            + b"GPU Active residency: 0.00%\n"
            + HEADER
            + PACKAGE % b"5"
            + PACKAGE % b"5"
            + b"Package 0 C-state residency: 101% (C6: 1% C6: 2%)\n"
        )
        self.assertEqual(report["status"], "partial")
        self.assertEqual(report["package_summary"]["count"], 1)
        self.assertEqual(report["package_summary"]["mean_w"], 0)
        self.assertNotIn("package_w", report["windows"][0])
        self.assertEqual(report["windows"][1]["gpu_active_percent"], 0)
        self.assertIsNone(report["windows"][2]["package_w"])
        self.assertIsNone(report["windows"][2]["package_c6_percent"])
        self.assertIsNone(report["windows"][2]["package_idle_percent"])

    def test_unavailable_or_invalid_log(self):
        self.assertEqual(probe.analyze_power(b"")["status"], "unavailable")
        self.assertIsNone(probe.analyze_power(HEADER + PACKAGE % b"NaN")["package_summary"])
        for invalid in (
            b"**** Sampled system activity invalid header\n" + PACKAGE % b"4",
            HEADER * 61,
            b" " * (2 * 1024 * 1024 + 1),
        ):
            with self.assertRaises(ValueError):
                probe.analyze_power(invalid)

    def collect(self, mode, meter_error=None, power_log=None):
        calls = []
        args = argparse.Namespace(
            mode=mode,
            scenario="idle-display-on",
            arm="A1",
            brightness=50,
            external_display="disconnected",
            power_log=power_log,
        )
        old_power = struct.pack(
            "<16Q", 285, 1, 10, 36 << 11, 42, 0, 0, 24, 24, 0, 0, 2, 10, 9, 72 << 23, 0
        )

        def run(command, *, timeout):
            calls.append((command, timeout))
            result = b""
            if command == BUILD:
                result = b"25G342\n"
            elif command == SOURCE:
                result = b"Now drawing from 'AC Power'\n -InternalBattery-0 (id=12345)\n"
            elif command == ACCELERATOR:
                result = plistlib.dumps(
                    [
                        {
                            "IORegistryEntryName": "PRIVATE",
                            "PerformanceStatistics": {"vramFreeBytes": 0},
                        }
                    ]
                )
            elif command == COMMAND:
                if meter_error is not None:
                    raise meter_error
                result = HEADER + PACKAGE % b"5"
            else:
                self.assertEqual(command[:-1], ("/usr/sbin/ioreg", "-a", "-r", "-d", "1", "-k"))
                self.assertIn(command[-1], KEYS)
                properties = {
                    "TGLPowerSample": {"TGLPowerSample": old_power},
                    "WEXEnhancedPhysicalPCI": {
                        "WEXEnhancedPhysicalPCI": 0x46A38086,
                        "WEXEnhancedEffectivePCI": 0x9A498086,
                        "WEXEnhancedRevision": 0x0C,
                    },
                    "N97FBDMCPolicy": {"N97FBDMCPolicy": struct.pack("<2I", 1, 0)},
                }.get(command[-1], {})
                result = plistlib.dumps([properties])
            return subprocess.CompletedProcess(command, 0, result, b"PRIVATE stderr")

        return probe.collect(args, run), calls

    def test_quick_emits_filtered_receipts_without_meter(self):
        report, calls = self.collect("quick")
        self.assertEqual({command[-1] for command, _ in calls if "-k" in command}, set(KEYS))
        self.assertEqual(len(calls), 10)
        self.assertEqual(report["macos_build"]["data"], "25G342")
        self.assertEqual(report["power_source_before"]["data"], "AC Power")
        self.assertEqual(
            report["wex_pci_identity"]["data"],
            [
                {"physical": "8086:46a3", "effective": "8086:9a49", "revision": 12},
            ],
        )
        self.assertNotIn("after", report)
        self.assertEqual(report["power"]["status"], "quick-mode")
        before = report["before"]
        driver = before["accelerators"]["data"]["accelerators"][0]
        self.assertEqual(driver["fields"]["vramFreeBytes"]["status"], "observed-zero")
        self.assertEqual(before["free_vram_bytes"], {"status": "unavailable"})
        self.assertEqual(
            before["display_dmc_policy"]["data"],
            [
                {"donor_dc6config": 1, "selected_dc6config": 0},
            ],
        )
        observed = before["scheduler_properties"]["TGLPowerSample"]["data"][0]
        self.assertEqual(observed["actual_mhz"], 600)
        self.assertEqual(observed["host_rps_answer_mhz"], 1200)
        self.assertNotIn("PRIVATE", json.dumps(report))
        self.assertNotIn("12345", json.dumps(report))

    def test_full_brackets_meter_and_keeps_partial_reports(self):
        report, calls = self.collect("full")
        self.assertEqual(calls[10], (COMMAND, 85))
        self.assertEqual(calls[-1][0], SOURCE)
        self.assertEqual(report["power_source_endpoints"], "same-at-endpoints")
        self.assertEqual(report["power"]["data"]["package_summary"]["mean_w"], 5)
        timed_out, _ = self.collect("full", subprocess.TimeoutExpired(COMMAND, 85))
        self.assertEqual(timed_out["power"], {"source": "live-powermetrics", "status": "timeout"})
        self.assertEqual(timed_out["after"]["accelerators"]["status"], "captured")
        with self.assertRaises(checked_exec.Cancelled):
            self.collect("full", checked_exec.Cancelled(2))

    def test_imported_log_never_invokes_sudo(self):
        with tempfile.TemporaryDirectory() as directory:
            file = Path(directory) / "old.log"
            file.write_bytes(HEADER + PACKAGE % b"5")
            report, calls = self.collect("full", power_log=file)
        self.assertNotIn(COMMAND, [command for command, _ in calls])
        self.assertEqual(report["power"]["source"], "separate-file-unpaired")

    def test_pci_identity_requires_physical_word_on_same_node(self):
        raw = plistlib.dumps(
            [
                {"WEXEnhancedEffectivePCI": 0x9A498086},
                {"WEXEnhancedPhysicalPCI": True},
                {"WEXEnhancedPhysicalPCI": 0xFFFFFFFF},
                {"WEXEnhancedPhysicalPCI": 0x46A38086, "WEXEnhancedRevision": "12"},
            ]
        )
        self.assertEqual(
            probe.pci_identity(raw),
            [
                {"physical": "8086:46a3", "effective": None, "revision": None},
            ],
        )
        self.assertEqual(probe.dmc_policy(plistlib.dumps([{"N97FBDMCPolicy": b"\x00" * 9}])), [])

    def test_executor_allows_only_fixed_operations(self):
        with patch.object(checked_exec, "_run") as launch:
            checked_exec.system(COMMAND)
            launch.assert_called_once_with(
                list(COMMAND), capture_output=True, timeout=30, check=False
            )
            for cmd in (
                COMMAND[:-1] + ("600",),
                ("/usr/bin/sudo", "-n", "/bin/sh"),
                ("/usr/sbin/ioreg", "-a", "-r", "-d", "1", "-k", "IOPlatformSerialNumber"),
            ):
                with self.assertRaises(ValueError):
                    checked_exec.system(cmd)

    def test_only_sampler_keeps_the_terminal_in_its_own_process_group(self):
        with (
            patch.object(checked_exec.subprocess, "Popen") as spawn,
            patch.object(checked_exec, "_collect_process", return_value=(0, (b"", b""))),
        ):
            checked_exec.system(COMMAND)
            options = spawn.call_args.kwargs
            self.assertEqual(options.get("process_group"), 0)
            self.assertFalse(options.get("start_new_session", False))
            self.assertEqual(options["stdin"], subprocess.DEVNULL)
            checked_exec.system(ACCELERATOR)
            options = spawn.call_args.kwargs
            self.assertTrue(options["start_new_session"])
            self.assertNotIn("process_group", options)


if __name__ == "__main__":
    unittest.main()
