#!/usr/bin/env python3
"""Host-only tests of normalized ownership accounting and CLI."""
import copy
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
from types import SimpleNamespace
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import gpu_memory_probe as probe
from checked_exec import offline_probe
import gpu_memory_provenance as provenance


def snapshot():
    return {"schema": "wex-memory-accounting-v1",
            "clients": [{"id": 900001}, {"id": 900002}],
            "contexts": [{"id": 100, "client": 900001}, {"id": 200, "client": 900002}],
            "queues": [{"id": 10, "context": 100, "client": 900001},
                       {"id": 11, "context": 100, "client": 900001},
                       {"id": 20, "context": 200, "client": 900002}],
            "allocations": [{"id": 1, "bytes": 4096, "queues": [10, 11]},
                            {"id": 2, "bytes": 8192, "queues": [10, 20]},
                            {"id": 3, "bytes": 1024, "queues": [20]},
                            {"id": 4, "bytes": 512, "queues": []}]}


class MemoryTests(unittest.TestCase):
    def test_texture_accounting_high_bit(self):
        value = 18446744072802095104
        report = probe.analyze_registry_text(f'"agpTextureCreationBytes"={value}')
        row = report["counters"]["agpTextureCreationBytes"]["distinct_values"][0]
        self.assertEqual(row["raw_decimal"], str(value))
        self.assertEqual(row["status"], "high-bit-set")

    def test_registry_series_deltas_require_one_unambiguous_observation(self):
        high = str(2**63 + 8)
        report = probe.analyze_registry_series([
            {"elapsed_ns": 0, "captured_at_utc": "2026-01-01T00:00:00+00:00",
             "registry_text": '"inUseSysMemoryBytes"=100'},
            {"elapsed_ns": 1_000_000_000, "captured_at_utc": "2026-01-01T00:00:01+00:00",
             "registry_text": '"inUseSysMemoryBytes"=125'},
            {"elapsed_ns": 2_000_000_000, "captured_at_utc": "2026-01-01T00:00:02+00:00",
             "registry_text": '"inUseSysMemoryBytes"=' + high},
            {"elapsed_ns": 3_000_000_000, "captured_at_utc": "2026-01-01T00:00:03+00:00",
             "registry_text": '"inUseSysMemoryBytes"=125'},
            {"elapsed_ns": 4_000_000_000, "captured_at_utc": "2026-01-01T00:00:04+00:00",
             "registry_text": '"inUseSysMemoryBytes"=125\n"inUseSysMemoryBytes"=125'},
            {"elapsed_ns": 5_000_000_000, "captured_at_utc": "2026-01-01T00:00:05+00:00",
             "registry_text": '"inUseVidMemoryBytes"=7'},
        ])
        samples = report["samples"]
        self.assertEqual(report["schema"], "wex-memory-registry-series-v1")
        self.assertEqual(samples[1]["counters"]["inUseSysMemoryBytes"]["delta_from_previous"],
                         {"status": "computed", "bytes": 25, "elapsed_ns": 1_000_000_000})
        self.assertEqual(samples[2]["counters"]["inUseSysMemoryBytes"]["delta_from_previous"]["status"],
                         "suspicious-value")
        self.assertEqual(samples[4]["counters"]["inUseSysMemoryBytes"]["delta_from_previous"]["status"],
                         "ambiguous-observation")
        self.assertEqual(samples[5]["counters"]["inUseSysMemoryBytes"]["delta_from_previous"]["status"],
                         "missing-observation")
        self.assertNotIn("registry_text", json.dumps(report))

    def test_series_consumes_snapshots_before_requesting_the_next(self):
        # A producer may reuse its record after the consumer requests more data.
        def captures():
            row = {"elapsed_ns": 0, "captured_at_utc": "2026-01-01T00:00:00+00:00",
                   "registry_text": '"inUseSysMemoryBytes"=12'}
            yield row
            row.update(elapsed_ns=1, registry_text='"inUseSysMemoryBytes"=16')
            yield row

        report = probe.analyze_registry_series(captures())
        counter = report["samples"][1]["counters"]["inUseSysMemoryBytes"]
        self.assertEqual(counter["delta_from_previous"]["bytes"], 4)

    def test_registry_series_rejects_nonmonotonic_and_malformed_samples(self):
        valid = {"elapsed_ns": 0, "captured_at_utc": "2026-01-01T00:00:00+00:00",
                 "registry_text": '"inUseSysMemoryBytes"=100'}
        for samples in ([valid, {**valid, "elapsed_ns": 0}],
                        [{**valid, "captured_at_utc": "not-a-time"}],
                        [{**valid, "elapsed_ns": True}],
                        [{**valid, "unexpected": "field"}]):
            with self.subTest(samples=samples), self.assertRaises(ValueError):
                probe.analyze_registry_series(samples)

    def test_temporal_collector_uses_read_only_ioreg_and_keeps_failures_as_gaps(self):
        class Clock:
            elapsed = 0

            def monotonic_ns(self):
                return self.elapsed

            def sleep(self, seconds):
                self.elapsed += int(seconds * 1_000_000_000)

        clock = Clock()
        calls = []

        class Result:
            stdout = '"inUseSysMemoryBytes"=100'

        def run(command, **kwargs):
            calls.append((command, kwargs))
            if len(calls) == 2:
                raise OSError("fixture failure")
            return Result()

        timestamps = iter(("2026-01-01T00:00:00+00:00", "2026-01-01T00:00:01+00:00",
                           "2026-01-01T00:00:02+00:00"))
        result = probe.collect_registry_series(3, 1, run_capture=run, sleep=clock.sleep,
                                               monotonic_ns=clock.monotonic_ns,
                                               utc_now=lambda: next(timestamps))
        self.assertEqual(len(calls), 3)
        self.assertEqual(calls[0][0], ["/usr/sbin/ioreg", "-r", "-c", "IOAccelerator", "-d", "1", "-l", "-w0"])
        self.assertTrue(calls[0][1]["check"])
        self.assertEqual([sample["capture_status"] for sample in result["samples"]],
                         ["ok", "capture-failed", "ok"])
        self.assertIsNone(result["samples"][1]["counters"])
        self.assertEqual([sample["elapsed_ns"] for sample in result["samples"]],
                         [0, 1_000_000_000, 2_000_000_000])

    def test_live_collection_overflow_is_failed_sample(self):
        elapsed = 0

        def sleep(seconds):
            nonlocal elapsed
            elapsed += round(seconds * 1_000_000_000)

        with patch.object(probe.checked_exec, "accelerator_snapshot",
                          side_effect=probe.checked_exec.OutputLimitError("stream budget")) as capture:
            report = probe.collect_registry_series(2, 1, sleep=sleep,
                                                   monotonic_ns=lambda: elapsed,
                                                   utc_now=lambda: "2026-01-01T00:00:00+00:00")
        self.assertEqual(capture.call_count, 2)
        self.assertTrue(all(not call.kwargs["xml"] for call in capture.call_args_list))
        self.assertTrue(all(row["capture_status"] == "capture-failed" for row in report["samples"]))

    def test_collection_budget_limits_timeouts_and_stops_at_deadline(self):
        elapsed = 0
        timeouts = []

        def sleep(seconds):
            nonlocal elapsed
            elapsed += round(seconds * 1_000_000_000)

        def run(command, **kwargs):
            timeout = kwargs["timeout"]
            timeouts.append(timeout)
            sleep(timeout)
            raise subprocess.TimeoutExpired(command, timeout)

        report = probe.collect_registry_series(
            17, 1, run_capture=run, sleep=sleep, monotonic_ns=lambda: elapsed,
            utc_now=lambda: "2026-01-01T00:00:00+00:00")
        self.assertEqual(timeouts, [15, 1])
        self.assertEqual([x["elapsed_ns"] for x in report["samples"]],
                         [15_000_000_000, 17_000_000_000])
        self.assertTrue(all(x["capture_status"] == "capture-failed"
                            for x in report["samples"]))

    def test_collection_does_not_start_at_exact_deadline(self):
        elapsed = 0
        calls = []

        def sleep(seconds):
            nonlocal elapsed
            elapsed += round(seconds * 1_000_000_000)

        def run(command, **kwargs):
            calls.append(kwargs["timeout"])
            return subprocess.CompletedProcess(command, 0, '"inUseSysMemoryBytes"=1')

        report = probe.collect_registry_series(
            2, 1, run_capture=run, sleep=sleep, monotonic_ns=lambda: elapsed,
            utc_now=lambda: "2026-01-01T00:00:00+00:00")
        self.assertEqual(calls, [2, 1])
        self.assertEqual([x["elapsed_ns"] for x in report["samples"]],
                         [0, 1_000_000_000])

    def test_collection_late_result_is_gap_and_no_further_capture(self):
        elapsed = 0
        calls = []

        def run(command, **kwargs):
            nonlocal elapsed
            calls.append(kwargs["timeout"])
            elapsed = 2_500_000_000
            return subprocess.CompletedProcess(command, 0, '"inUseSysMemoryBytes"=1')

        report = probe.collect_registry_series(
            2, 1, run_capture=run, monotonic_ns=lambda: elapsed,
            utc_now=lambda: "2026-01-01T00:00:00+00:00")
        self.assertEqual(calls, [2])
        self.assertEqual(report["samples"][0]["elapsed_ns"], 2_500_000_000)
        self.assertEqual(report["samples"][0]["capture_status"], "capture-failed")
        self.assertIsNone(report["samples"][0]["counters"])

    def test_collection_checks_deadline_again_after_sleep(self):
        elapsed = 0
        calls = []

        def sleep(seconds):
            nonlocal elapsed
            elapsed = 2_100_000_000

        def run(command, **kwargs):
            calls.append(kwargs["timeout"])
            return subprocess.CompletedProcess(command, 0, '"inUseSysMemoryBytes"=1')

        report = probe.collect_registry_series(
            2, 1, run_capture=run, sleep=sleep, monotonic_ns=lambda: elapsed,
            utc_now=lambda: "2026-01-01T00:00:00+00:00")
        self.assertEqual(calls, [2])
        self.assertEqual(len(report["samples"]), 1)

    def test_partition_no_double_count(self):
        r = probe.analyze(snapshot())
        self.assertEqual(r["bytes"], {"valid_observed_total": 13824,
                         "exclusive": 5120, "shared": 8192, "unattributed": 512})
        self.assertEqual(r["clients"], [{"ordinal": 1, "exclusive_observed_bytes": 4096},
                                        {"ordinal": 2, "exclusive_observed_bytes": 1024}])
        self.assertEqual(r["allocations"], {"observed": 4, "invalid_size": 0,
                         "exclusive": 2, "shared": 1, "unattributed": 1})
        self.assertNotIn("900001", json.dumps(r))
        self.assertNotIn("900002", json.dumps(r))

    def test_conflicting_queue_owner_revokes_attribution(self):
        s = snapshot()
        s["queues"][1]["client"] = 900002
        r = probe.analyze(s)
        self.assertEqual(r["queues"], {"observed": 3, "resolved": 2})
        self.assertEqual(r["bytes"]["unattributed"], 4608)
        self.assertEqual(r["clients"][0]["exclusive_observed_bytes"], 0)

    def test_unknown_context_and_missing_link(self):
        s = snapshot()
        s["contexts"][0]["client"] = 42
        s["allocations"][2]["queues"].append(99)
        r = probe.analyze(s)
        self.assertEqual(r["contexts"]["resolved"], 1)
        self.assertEqual(r["queues"]["resolved"], 1)
        self.assertEqual(r["bytes"]["unattributed"], 13824)
        self.assertEqual(r["bytes"]["exclusive"], 0)

    def test_invalid_sizes_not_zero_bytes_evidence(self):
        for invalid in (0, -1, True, None, 1.0, 2**64 - 1, 2**64):
            s = snapshot()
            s["allocations"][0]["bytes"] = invalid
            r = probe.analyze(s)
            self.assertEqual(r["allocations"]["invalid_size"], 1)
            self.assertEqual(r["bytes"]["valid_observed_total"], 9728)

    def test_aggregate_overflow(self):
        s = snapshot()
        s["allocations"][0]["bytes"] = 2**64 - 2
        with self.assertRaises(ValueError):
            probe.analyze(s)

    def test_duplicate_identity_and_link(self):
        for group in ("clients", "contexts", "queues", "allocations"):
            s = snapshot()
            s[group].append(copy.deepcopy(s[group][0]))
            with self.assertRaises(ValueError):
                probe.analyze(s)
        s = snapshot()
        s["allocations"][0]["queues"] = [10, 10]
        with self.assertRaises(ValueError):
            probe.analyze(s)

    def test_invalid_schema_and_bounds(self):
        for s in ({}, [], {**snapshot(), "schema": "other"},
                  {**snapshot(), "private": "secret"},
                  {**snapshot(), "clients": [{"id": True}]},
                  {**snapshot(), "clients": [{"id": i + 1} for i in range(probe.MAX_RECORDS + 1)]}):
            with self.assertRaises(ValueError):
                probe.analyze(s)
        s = snapshot()
        s["allocations"][0]["queues"] = list(range(1, probe.MAX_LINKS + 2))
        with self.assertRaises(ValueError):
            probe.analyze(s)

    def test_empty_snapshot(self):
        s = {"schema": probe.SCHEMA, "clients": [], "contexts": [],
             "queues": [], "allocations": []}
        r = probe.analyze(s)
        self.assertEqual(r["bytes"]["valid_observed_total"], 0)
        self.assertEqual(r["clients"], [])
        self.assertEqual(r["allocations"]["observed"], 0)

    def test_real_gart_relation_and_ambiguity(self):
        samples = [(290161664, 7226031104, 1291395072, 18446744072708318208),
                   (440275968, 7075916800, 1286832128, 18446744072862995456),
                   (373265408, 7142927360, 1291108352, 18446744072791708672),
                   (334947328, 7181245440, 1223651328, 18446744072820847616),
                   (274306048, 7241886720, 1286098944, 18446744072697758720),
                   (215667712, 7300525056, 1291108352, 18446744072634110976)]
        for used, free, orphan, raw in samples:
            row = ('"PerformanceStatistics" = {"gartUsedBytes"=' + str(used)
                   + ',"gartFreeBytes"=' + str(free)
                   + ',"orphanedReusableSysMemoryBytes"=' + str(orphan)
                   + ',"inUseSysMemoryBytes"=' + str(raw) + '}')
            result = probe.gart_relation(row)
            self.assertTrue(result["modular_match"])
            self.assertTrue(result["negative_difference"])
            self.assertEqual(result["gart_capacity_bytes"], 7 * 1024**3)
            self.assertEqual(probe.gart_relation(row + "\n" + row)["status"],
                             "missing-or-ambiguous-statistics")
            self.assertFalse(probe.gart_relation(row.replace(str(raw), "0"))["modular_match"])

    def test_ci239_memory_accounting_transition(self):
        # Sanitized physical captures: one row per observation, no kernel addresses.
        values = [(404609536, 7111583232, 395759616, 8849920, 524288),
                  (288000000, 7228192768, 390225920, 18446744073607325696,
                   18446744071613440000)]
        reports = []
        for used, free, orphan, raw, agp in values:
            row = ('"PerformanceStatistics" = {"gartUsedBytes"=' + str(used)
                   + ',"gartFreeBytes"=' + str(free)
                   + ',"orphanedReusableSysMemoryBytes"=' + str(orphan)
                   + ',"inUseSysMemoryBytes"=' + str(raw)
                   + ',"agpTextureCreationBytes"=' + str(agp) + '}')
            reports.append(probe.analyze_registry_text(row))
        self.assertEqual([x["gart_relation"]["difference_bytes"] for x in reports],
                         ["8849920", "-102225920"])
        self.assertTrue(all(x["gart_relation"]["modular_match"] for x in reports))
        self.assertTrue(all(x["gart_relation"]["gart_capacity_bytes"] == 7 * 1024**3
                            for x in reports))
        agp = reports[1]["counters"]["agpTextureCreationBytes"]["distinct_values"][0]
        self.assertEqual(agp["status"], "high-bit-set")
        self.assertEqual(agp["signed_int64_candidate"], "-2096111616")

    def test_ci241_memory_accounting(self):
        values = [(316144640, 7200048128, 1567412224, 18446744072458284032),
                  (333347840, 7182844928, 1571504128, 18446744072471395328)]
        for used, free, orphan, raw in values:
            row = ('"PerformanceStatistics" = {"gartUsedBytes"=' + str(used)
                   + ',"gartFreeBytes"=' + str(free)
                   + ',"orphanedReusableSysMemoryBytes"=' + str(orphan)
                   + ',"inUseSysMemoryBytes"=' + str(raw) + '}')
            report = probe.gart_relation(row)
            self.assertTrue(report["modular_match"])
            self.assertTrue(report["negative_difference"])
            self.assertEqual(report["difference_bytes"], str(used-orphan))
            self.assertEqual(report["gart_capacity_bytes"], 7*1024**3)

    def test_registry_text_high_bit_and_duplicates(self):
        raw = "18446744073622759680"
        text = ('"inUseSysMemoryBytes"=' + raw + '\n') * 2
        text += '"inUseVidMemoryBytes"=0, "orphanedReusableSysMemoryBytes"=393453568'
        report = probe.analyze_registry_text(text)["counters"]
        self.assertEqual(report["inUseSysMemoryBytes"]["distinct_values"], [
            {"raw_decimal": raw, "occurrences": 2, "status": "high-bit-set",
             "signed_int64_candidate": "-86791936"}])
        self.assertEqual(report["inUseVidMemoryBytes"]["distinct_values"][0]["raw_decimal"], "0")
        self.assertEqual(report["orphanedNonReusableSysMemoryBytes"]["distinct_values"], [])

    def test_registry_text_boundaries_and_invalid(self):
        text = '\n'.join('"inUseSysMemoryBytes"=' + str(x) for x in
                         (2**63 - 1, 2**63, 2**64 - 1, 2**64, -1, "secret", "1.5"))
        report = probe.analyze_registry_text(text)["counters"]["inUseSysMemoryBytes"]
        self.assertEqual(report["invalid_tokens"], 4)
        self.assertEqual([r["status"] for r in report["distinct_values"]],
                         ["unsigned-observed", "high-bit-set", "all-ones-ambiguous"])
        self.assertNotIn("signed_int64_candidate", report["distinct_values"][-1])
        self.assertNotIn("secret", json.dumps(report))
        with self.assertRaises(ValueError):
            probe.analyze_registry_text(" " * (probe.MAX_INPUT + 1))

    def test_registry_text_cli(self):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "registry.txt"
            path.write_text('"inUseSysMemoryBytes"=18446744073622759680')
            r = offline_probe("gpu_memory_probe", path, registry_text=True)
            self.assertEqual(r.returncode, 0, r.stderr)
            self.assertEqual(json.loads(r.stdout)["schema"], "wex-memory-registry-text-v1")
            path.write_bytes(b"\xff")
            self.assertEqual(offline_probe("gpu_memory_probe", path, registry_text=True).returncode, 2)

    def test_cli_and_privacy(self):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "memory.json"
            path.write_text(json.dumps(snapshot()))
            r = offline_probe("gpu_memory_probe", path)
            self.assertEqual(r.returncode, 0, r.stderr)
            self.assertEqual(json.loads(r.stdout)["bytes"]["shared"], 8192)
            self.assertNotIn(b"900001", r.stdout)
            path.write_text(json.dumps({"private": "SECRET"}))
            r = offline_probe("gpu_memory_probe", path)
            self.assertEqual(r.returncode, 2)
            self.assertNotIn(b"SECRET", r.stderr)
            path.write_bytes(b" " * (probe.MAX_INPUT + 1))
            self.assertEqual(offline_probe("gpu_memory_probe", path).returncode, 2)


class RetentionTests(unittest.TestCase):
    def test_collection_minimum_quiet_interval(self):
        elapsed = 0
        starts = []
        durations = iter((3, 0, 2, 0, 0, 0, 0, 0, 0, 0))

        def sleep(seconds):
            nonlocal elapsed
            elapsed += round(seconds * 1_000_000_000)

        def run(command, **kwargs):
            starts.append(elapsed)
            sleep(next(durations))
            self.assertEqual(command, ["/usr/sbin/ioreg", "-r", "-c", "IOAccelerator", "-d", "1", "-l", "-w0"])
            return SimpleNamespace(stdout='"gartUsedBytes"=100')

        result = probe.collect_registry_series(
            10, 1, run_capture=run, sleep=sleep, monotonic_ns=lambda: elapsed,
            utc_now=lambda: '2026-01-01T00:00:00+00:00')
        self.assertEqual(starts, [0, 4_000_000_000, 5_000_000_000, 8_000_000_000, 9_000_000_000])
        self.assertEqual(result['collection']['minimum_quiet_seconds'], 1)
        self.assertEqual(result['collection']['samples_collected'], 5)

    def test_retention_segments_do_not_bridge_invalid_samples(self):
        key = 'gartUsedBytes'
        texts = [f'"{key}"=100', f'"{key}"=140', f'"{key}"=120', None,
                 f'"{key}"=80', f'"{key}"=80\n"{key}"=80', f'"{key}"=90',
                 f'"{key}"={1 << 63}', f'"{key}"=100', f'"{key}"=oops',
                 f'"{key}"=110', f'"{key}"=90', '"gartFreeBytes"=900',
                 f'"{key}"={2**64-1}', f'"{key}"=0']
        report = probe.analyze_registry_series([
            {'elapsed_ns': i * 1_000_000_000,
             'captured_at_utc': '2026-01-01T00:00:00+00:00', 'registry_text': text}
            for i, text in enumerate(texts)])
        result = report['counter_segments'][key]
        self.assertEqual(result['valid_samples'], 9)
        self.assertEqual(result['unusable_samples'], 6)
        self.assertEqual([s['samples'] for s in result['segments']], [3, 1, 1, 1, 2, 1])
        self.assertEqual(result['segments'][0], {
            'first_elapsed_ns': 0, 'last_elapsed_ns': 2_000_000_000,
            'samples': 3, 'first_bytes': 100, 'last_bytes': 120,
            'minimum_bytes': 100, 'peak_bytes': 140, 'change_bytes': 20})
        self.assertEqual([s['change_bytes'] for s in result['segments']], [20, None, None, None, -20, None])
        self.assertEqual(report['counter_segments']['gartFreeBytes']['valid_samples'], 1)
        self.assertEqual(result['segments'][-1]['first_bytes'], 0)

    def test_incomplete_counter_occurrence_breaks_retention_segment(self):
        key = 'gartUsedBytes'
        texts = [f'"{key}"=100', f'"{key}"=120\n"{key}"=', f'"{key}"=140']
        report = probe.analyze_registry_series([
            {'elapsed_ns': i * 1_000_000_000,
             'captured_at_utc': '2026-01-01T00:00:00+00:00', 'registry_text': text}
            for i, text in enumerate(texts)])
        result = report['counter_segments'][key]
        self.assertEqual(result['valid_samples'], 2)
        self.assertEqual(result['unusable_samples'], 1)
        self.assertEqual([s['samples'] for s in result['segments']], [1, 1])
        self.assertEqual(probe.analyze_registry_text(texts[1])['counters'][key]['invalid_tokens'], 1)

    def test_summary_of_missing_counter_has_no_inferred_zero(self):
        report = probe.analyze_registry_series([
            {'elapsed_ns': 0, 'captured_at_utc': '2026-01-01T00:00:00+00:00',
             'registry_text': '"inUseSysMemoryBytes"=100'}])
        self.assertEqual(report['counter_segments']['gartUsedBytes'], {
            'valid_samples': 0, 'unusable_samples': 1, 'segments': []})


class RegistryProvenanceTests(unittest.TestCase):
    def test_same_entry_two_property_locations_are_not_summed(self):
        p = {"gartUsedBytes": 4096, "orphanedReusableSysMemoryBytes": 8192,
             "inUseSysMemoryBytes": (1 << 64) - 4096}
        root = {"IORegistryEntryID": 123, **p, "PerformanceStatistics": p,
                "IOPlatformSerialNumber": "PRIVATE"}
        report = provenance.analyze([root])
        self.assertEqual(len(report["observations"]), 2)
        self.assertEqual({r["location"] for r in report["observations"]},
                         {"direct", "PerformanceStatistics"})
        self.assertEqual({r["entry_id"] for r in report["observations"]}, {"123"})
        self.assertEqual(report["observations"][1]["counters"]["inUseSysMemoryBytes"],
                         {"status": "high-bit-set", "raw_decimal": str((1 << 64) - 4096)})
        self.assertNotIn("PRIVATE", repr(report))

    def test_distinct_and_repeated_entries_are_preserved(self):
        def node(identity):
            return {"IORegistryEntryID": identity, "gartUsedBytes": 0}
        report = provenance.analyze([node(1), {**node(2), "IORegistryEntryChildren": [node(1)]}])
        self.assertEqual([r["entry_id"] for r in report["observations"]], ["1", "2", "1"])
        self.assertEqual([r["repeated_entry_id"] for r in report["observations"]],
                         [True, False, True])

    def test_invalid_identity_and_counter_remain_unknown(self):
        report = provenance.analyze([{"IORegistryEntryID": True, "gartUsedBytes": False,
                           "gartFreeBytes": (1 << 64) - 1, "inUseSysMemoryBytes": -1,
                           "PerformanceStatistics": "private malformed value"}])
        direct, stats = report["observations"]
        self.assertIsNone(direct["entry_id"])
        self.assertEqual(direct["counters"]["gartUsedBytes"], {"status": "invalid"})
        self.assertEqual(direct["counters"]["gartFreeBytes"], {"status": "invalid"})
        self.assertEqual(direct["counters"]["inUseSysMemoryBytes"], {"status": "invalid"})
        self.assertNotIn("inUseVidMemoryBytes", direct["counters"])
        self.assertEqual(stats["status"], "invalid")
        self.assertNotIn("private malformed value", repr(report))

    def test_invalid_tree_rejected(self):
        for value in ({}, [42], [{"IORegistryEntryChildren": {}}]):
            with self.subTest(value=value), self.assertRaises(ValueError):
                provenance.analyze(value)

    def test_provenance_cli_safe_plist(self):
        import contextlib
        import io
        import plistlib
        from unittest.mock import patch

        def invoke(raw):
            stdout, stderr = io.StringIO(), io.StringIO()
            with patch.object(provenance.sys, "stdin", SimpleNamespace(buffer=io.BytesIO(raw))), \
                 contextlib.redirect_stdout(stdout), contextlib.redirect_stderr(stderr):
                status = provenance.main()
            return status, stdout.getvalue(), stderr.getvalue()

        raw = plistlib.dumps([{"IORegistryEntryID": 12,
                               "PerformanceStatistics": {"gartUsedBytes": 0},
                               "private": "NOT_EXPORTED"}])
        status, stdout, stderr = invoke(raw)
        self.assertEqual(status, 0)
        self.assertEqual(stderr, "")
        self.assertNotIn("NOT_EXPORTED", stdout)
        self.assertEqual(json.loads(stdout)["observations"][0]["entry_id"], "12")
        status, stdout, stderr = invoke(b"not a plist")
        self.assertEqual(status, 2)
        self.assertEqual(stdout, "")
        self.assertIn("Invalid or oversized registry plist", stderr)


if __name__ == "__main__":
    unittest.main()
