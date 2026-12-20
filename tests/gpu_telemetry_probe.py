#!/usr/bin/env python3
"""Host-only fixtures for observed accelerator statistic keys and redaction."""
import importlib.util
import json
from pathlib import Path
import plistlib
import struct
import subprocess
import sys
import tempfile
import unittest

TOOLS = Path(__file__).resolve().parents[1] / "tools"
sys.path.insert(0, str(TOOLS))
spec = importlib.util.spec_from_file_location("wex_gpu_telemetry_probe", TOOLS / "gpu_telemetry_probe.py")
probe = importlib.util.module_from_spec(spec)
spec.loader.exec_module(probe)


class TelemetryTests(unittest.TestCase):
    def test_zero_is_observation_not_missing(self):
        fields = probe.summarize({"Device Utilization %": 0})["fields"]
        self.assertEqual(fields["Device Utilization %"], {"status": "observed-zero", "value": 0})
        self.assertEqual(fields["Device Utilization % at cur p-state"], {"status": "missing"})

    def test_hackintool_counter_is_reported_per_accelerator(self):
        stats = [{"gartFreeBytes": 42}, {"vramFreeBytes": 0}, {"vramFreeBytes": 2**20 - 1},
                 {"vramFreeBytes": 2**64 - 1}, {"vramFreeBytes": "0"}]
        report = probe.analyze(plistlib.dumps([{"PerformanceStatistics": item} for item in stats]))
        observed = [item["fields"]["vramFreeBytes"] for item in report["accelerators"]]
        self.assertEqual(observed, [
            {"status": "missing"},
            {"status": "observed-zero", "value": 0},
            {"status": "observed", "value": 2**20 - 1},
            {"status": "suspect-all-ones"},
            {"status": "invalid-type-or-range"},
        ])

    def test_percent_boundary_and_type(self):
        for n in (1, 100):
            self.assertEqual(probe.classify(n, "percent"), {"status": "observed", "value": n})
        self.assertEqual(probe.classify(101, "percent")["status"], "invalid-percent-range")
        for invalid in (True, -1, 2**64, "25", 25.5, None):
            self.assertEqual(probe.classify(invalid, "percent")["status"], "invalid-type-or-range")

    def test_all_ones_and_possible_signed_artifact(self):
        self.assertEqual(probe.classify(2**64 - 1, "texture-bytes"), {"status": "suspect-all-ones"})
        for n in (2**63, 2**64 - 607698944):
            self.assertEqual(probe.classify(n, "texture-bytes"), {"status": "suspect-high-bit", "value": n})
        self.assertEqual(probe.classify(74960896, "texture-bytes")["status"], "observed")
        self.assertEqual(probe.classify(2**63, "bytes")["status"], "observed")

    def test_accounting_anomaly_is_not_corrected_or_hidden(self):
        value = 18446744073627763200
        fields = probe.summarize({"inUseSysMemoryBytes": value, "agpTextureCreationBytes": value})["fields"]
        for key in ("inUseSysMemoryBytes", "agpTextureCreationBytes"):
            self.assertEqual(fields[key], {"status": "suspect-high-bit", "value": value})
        self.assertEqual(fields["inUseVidMemoryBytes"], {"status": "missing"})

    def test_memory_relationship(self):
        for size, used, expected in ((7516192768, 297131008, "within-reported-size"),
                                     (4, 4, "within-reported-size"),
                                     (4, 5, "used-exceeds-reported-size"),
                                     (0, 1, "used-exceeds-reported-size"),
                                     (2**64 - 1, 1, "unavailable")):
            self.assertEqual(probe.summarize({"gartSizeBytes": size, "gartUsedBytes": used})
                             ["gart_relationship"], expected)
        self.assertEqual(probe.summarize({"gartUsedBytes": 0})["gart_relationship"], "unavailable")

    def test_separate_accelerators_no_child_mixing(self):
        raw = plistlib.dumps([
            {"IORegistryEntryName": "PRIVATE", "PerformanceStatistics": {"Device Utilization %": 0,
             "gartSizeBytes": 100, "serial-number": "SECRET"}, "IORegistryEntryChildren": [
                 {"PerformanceStatistics": {"gartUsedBytes": 99}}]},
            {"PerformanceStatistics": {"Device Utilization %": 75, "gartUsedBytes": 50}},
            {}])
        report = probe.analyze(raw)
        self.assertEqual(report["accelerator_count"], 3)
        a, b, c = report["accelerators"]
        self.assertEqual(a["fields"]["gartUsedBytes"]["status"], "missing")
        self.assertEqual(b["fields"]["gartSizeBytes"]["status"], "missing")
        self.assertEqual(a["gart_relationship"], "unavailable")
        self.assertEqual(b["gart_relationship"], "unavailable")
        self.assertEqual(c, {"status": "unavailable"})
        self.assertNotIn("PRIVATE", json.dumps(report))
        self.assertNotIn("SECRET", json.dumps(report))

    def test_binary_and_xml_equal(self):
        roots = [{"PerformanceStatistics": {"agpTextureCreationBytes": 2**64 - 607698944}}]
        self.assertEqual(probe.analyze(plistlib.dumps(roots)),
                         probe.analyze(plistlib.dumps(roots, fmt=plistlib.FMT_BINARY)))

    def test_invalid_root_and_empty(self):
        self.assertEqual(probe.analyze(plistlib.dumps([]))["accelerator_count"], 0)
        for roots in ({}, ["invalid"]):
            with self.assertRaises(ValueError):
                probe.analyze(plistlib.dumps(roots))

    def test_scheduler_csb_exact_layout_and_redaction(self):
        words = []
        for i in range(6):
            words.extend([0xDEADBEEF, i, 4 if i == 0 else 0, 100, 2, 1, 3,
                          0x12345678, 1, int(i == 0)])
        raw = struct.pack("<60Q", *words)
        report = probe.decode_csb(raw)
        self.assertEqual(report["status"], "observed-nonatomic")
        self.assertEqual(report["engines"][0]["error"], 4)
        self.assertEqual(report["engines"][0]["mmio_fallback"], 1)
        self.assertNotIn(str(0xDEADBEEF), json.dumps(report))
        self.assertNotIn(str(0x12345678), json.dumps(report))
        self.assertEqual(probe.decode_csb(raw[:-1])["status"], "unsupported-layout")
        words[1] = 12
        self.assertEqual(probe.decode_csb(struct.pack("<60Q", *words))["status"],
                         "unsupported-or-inconsistent-layout")

    def test_csb_new_errors_and_engine_separation(self):
        words = []
        for i, error in enumerate((0, 4, 5, 6, 7, 1)):
            words.extend([0xDEADBEEF, i, error, 100 + i, i, i, 3,
                          0x12345678, 1, 1])
        report = probe.decode_csb(struct.pack("<60Q", *words))
        self.assertEqual(report["status"], "observed-nonatomic")
        self.assertEqual([row["error_name"] for row in report["engines"]],
                         ["none", "rejected", "conflicting-sample",
                          "reentrant-drain", "reset-during-drain", "not-initialized"])
        self.assertEqual([row["consumed"] for row in report["engines"]], list(range(100, 106)))
        self.assertNotIn(str(0xDEADBEEF), json.dumps(report))
        self.assertNotIn(str(0x12345678), json.dumps(report))
        words[2] = 8
        self.assertEqual(probe.decode_csb(struct.pack("<60Q", *words))["status"],
                         "unsupported-or-inconsistent-layout")

    def test_scheduler_power_actual_and_requested_are_distinct(self):
        q = [285, 1, 1000, 36 << 11, 100, 0, 0, 24, 24, 0, 0, 2, 10, 9, 72 << 23, 0]
        report = probe.decode_power(struct.pack("<16Q", *q))
        self.assertEqual(report["actual_mhz"], 600)
        self.assertEqual(report["host_rps_answer_mhz"], 1200)
        self.assertEqual(report["rc6_ticks"], 100)
        q[11] = 512
        self.assertEqual(probe.decode_power(struct.pack("<16Q", *q))["status"], "unavailable")
        q[11] = 2
        q[4] = 2**32 - 1
        self.assertEqual(probe.decode_power(struct.pack("<16Q", *q))["status"],
                         "invalid-register-word")
        q[0] = 284
        self.assertEqual(probe.decode_power(struct.pack("<16Q", *q))["status"], "unsupported-layout")

    def test_host_rps_invalid_encoding_and_nonatomic_counters(self):
        q = [285, 1, 1000, 36 << 11, 100, 0, 0, 24, 24, 0, 0, 2, 10, 9, 72 << 23, 0x00060018]
        def decode():
            return probe.decode_power(struct.pack("<16Q", *q))
        valid = decode()
        self.assertEqual(valid["host_rps_answer_mhz"], 1200)
        self.assertEqual(valid["rps_rpn_mhz"], 300)
        self.assertEqual(valid["rps_rp0_mhz"], 1200)
        self.assertEqual(valid["rps_cap_source"], "last-host-answer")
        for encoded in (511 << 23, 256 << 23, 71 << 23, (72 << 23) | 1, 0):
            q[14] = encoded
            report = decode()
            self.assertEqual(report["rps_answer_status"], "invalid-encoding")
            self.assertNotIn("host_rps_answer_mhz", report)
            self.assertEqual(report["actual_mhz"], 600)
        q[14] = 72 << 23
        q[12] = 8
        report = decode()
        self.assertEqual(report["rps_answer_status"], "inconsistent-counters")
        self.assertNotIn("host_rps_answer_mhz", report)
        q[12] = 10
        q[15] = 0x00060017
        self.assertEqual(decode()["rps_answer_status"], "outside-observed-cap-nonatomic")
        q[15] = 0xffffffff
        self.assertEqual(decode()["rps_cap_status"], "invalid-cap")
        q[3] = 0
        self.assertEqual(decode()["actual_frequency_status"], "observed-zero")
        q[0] = 1285
        report = probe.decode_power(struct.pack("<16Q", *q), 1285)
        self.assertEqual(report["rps_cap_source"], "current-mirror")

    def test_display13_power_schema_is_bound_to_property(self):
        q = [1285, 1, 1000, 36 << 11, 100, 0, 0, 3, 4, 0, 0, 2, 10, 9, 15 << 23, 0]
        raw = struct.pack("<16Q", *q)
        self.assertEqual(probe.decode_power(raw)["status"], "unsupported-layout")
        report = probe.analyze_scheduler(plistlib.dumps([
            {"N97GTPowerSample": raw, "IORegistryEntryName": "FIXTURE"},
            {"TGLPowerSample": raw}]))
        rows = report["power"]
        self.assertEqual(len(rows), 2)
        self.assertEqual(rows[0]["status"], "unsupported-layout")
        self.assertEqual(rows[1]["source_schema"], 1285)
        self.assertEqual(rows[1]["actual_mhz"], 600)
        self.assertEqual(rows[1]["host_rps_answer_mhz"], 250)
        self.assertEqual(rows[1]["rc6_ticks"], 100)
        self.assertNotIn("FIXTURE", json.dumps(report))
        q[0] = 285
        self.assertEqual(probe.decode_power(struct.pack("<16Q", *q), 1285)["status"],
                         "unsupported-layout")
        q[0] = 1285
        q[1] = 0
        self.assertEqual(probe.decode_power(struct.pack("<16Q", *q), 1285)["status"],
                         "unavailable")
        q[1] = 1
        q[4] = 0xffffffff
        self.assertEqual(probe.decode_power(struct.pack("<16Q", *q), 1285)["status"],
                         "invalid-register-word")

    def test_recovery_records_and_redaction(self):
        q = [2, 1] + [0] * (16 * 16)
        q[2:18] = [123, 1, 10, 20, 0xDEADBEEF, 0xDEADBEEF, 0xDEADBEEF,
                   0xDEADBEEF, 3, 4, 5, 1, 2, 7, 6, 1]
        raw = struct.pack("<258Q", *q)
        report = probe.decode_recovery(raw)
        self.assertEqual(report["calls"], 2)
        self.assertEqual(report["returns"], 1)
        self.assertEqual(report["retained_records"], [
            {"sequence": 1, "reset_ok": True, "stamp_status": "timed-out",
             "failures_before": 4, "failures_after": 5}])
        self.assertNotIn(str(0xDEADBEEF), json.dumps(report))
        self.assertEqual(probe.decode_recovery(raw[:-1])["status"], "unsupported-layout")
        q[17] = 2
        self.assertEqual(probe.decode_recovery(struct.pack("<258Q", *q))["status"],
                         "unsupported-or-inconsistent-layout")

    def test_scheduler_catchup_layout_and_boot_counters(self):
        raw = struct.pack("<4Q", 1, 1, 14, 20)
        snapshot = plistlib.dumps([{"WEXADLPRCSCatchup": raw}])
        self.assertEqual(probe.analyze_scheduler(snapshot)["csb_catchup"], [
            {"status": "observed-nonatomic", "attached": True, "batches": 14, "events": 20}])
        for invalid in (raw[:-1], struct.pack("<4Q", 2, 1, 14, 20),
                        struct.pack("<4Q", 1, 2, 14, 20)):
            self.assertEqual(probe.decode_csb_catchup(invalid), {"status": "unsupported-layout"})

    def test_scheduler_snapshot_separation_and_missing(self):
        report = probe.analyze_scheduler(plistlib.dumps([
            {"WEXEnhancedNoCCSConfigured": True, "IORegistryEntryName": "PRIVATE",
             "IORegistryEntryChildren": [{"TGLPowerSample": b"bad"}]},
            {"WEXEnhancedNoCCSConfigured": False}]))
        self.assertEqual(sorted(report["noccs_configured"]), [False, True])
        self.assertEqual(report["power"], [{"status": "unsupported-layout"}])
        self.assertEqual(report["csb"], [])
        self.assertEqual(report["csb_catchup"], [])
        self.assertNotIn("PRIVATE", json.dumps(report))
        with self.assertRaises(ValueError):
            probe.analyze_scheduler(plistlib.dumps([{"IORegistryEntryChildren": "bad"}]))

    def test_cli(self):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "snapshot.plist"
            cmd = [sys.executable, probe.__file__, "--snapshot", str(path)]
            path.write_bytes(plistlib.dumps([{"PerformanceStatistics": {"recoveryCount": 0}}]))
            p = subprocess.run(cmd, capture_output=True, check=True)
            self.assertEqual(p.returncode, 0, p.stderr)
            self.assertEqual(json.loads(p.stdout)["accelerators"][0]["fields"]["recoveryCount"],
                             {"status": "observed-zero", "value": 0})
            path.write_bytes(b"<plist><PRIVATE>")
            p = subprocess.run(cmd, capture_output=True, check=False)
            self.assertEqual(p.returncode, 2)
            self.assertNotIn(b"PRIVATE", p.stderr)
            path.write_bytes(b" " * (probe.MAX_INPUT + 1))
            self.assertEqual(subprocess.run(cmd, capture_output=True, check=False).returncode, 2)


if __name__ == "__main__":
    unittest.main()
