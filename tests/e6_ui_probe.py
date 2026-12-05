#!/usr/bin/env python3
"""Host-only checks for the integrated E6 responsiveness receipt."""
import contextlib
import copy
import io
import json
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import e6_ui_probe as probe


def sample():
    return {"schema": 1, "workload": "windowed-clear-v1",
            "attempts": 4, "submitted": 4, "started_s": 100, "queue_ready_s": 100.01,
            "same_display": True, "command_errors": 0, "refresh_hz": 59.94,
            "refresh": {"numerator": 60000, "denominator": 1001},
            "rows": [{"index": i, "presented_s": 100.1 + i * 1001 / 60000, "gpu_ms": 1}
                     for i in range(4)]}


class ProbeTests(unittest.TestCase):
    def test_fractional_refresh_and_first_frame(self):
        result = probe.analyze(sample())
        self.assertEqual(result["nominal_period_ms"], 16.683333)
        self.assertEqual(result["first_present_ms"], 100)
        self.assertEqual(result["long_gaps"], 0)
        self.assertTrue(result["mode_refresh_consistent"])

    def test_missing_and_zero_not_silent_success(self):
        data = sample()
        data["rows"][1]["presented_s"] = 0
        del data["rows"][2]["presented_s"]
        result = probe.analyze(data)
        self.assertEqual(result["missing_or_zero_presentation"], 2)
        self.assertEqual(result["long_gaps"], 1)

    def test_invalid_capture(self):
        data = sample()
        for key, value in (("same_display", False), ("command_errors", 1), ("attempts", 91)):
            bad = {**data, key: value}
            with self.assertRaises(ValueError):
                probe.analyze(bad)
        bad = copy.deepcopy(data)
        bad["rows"][1]["presented_s"] = 99
        with self.assertRaises(ValueError):
            probe.analyze(bad)
        bad = copy.deepcopy(data)
        bad["rows"][1]["index"] = 0
        with self.assertRaises(ValueError):
            probe.analyze(bad)

    def test_queue_and_clock_contract(self):
        data = sample()
        data.update(max_in_flight=1, peak_in_flight=1, pending_commands=0, admission_skips=0)
        for row in data["rows"]:
            row.update(commit_s=row["presented_s"] - 0.01, prepare_ms=0.2,
                       completed_s=row["presented_s"] - 0.005)
        report = probe.analyze(data)
        self.assertEqual(report["commit_to_present_ms"]["median"], 10)
        self.assertEqual(report["commit_to_completion_callback_ms"]["median"], 5)
        self.assertEqual(report["interval_ms"]["p99"], 16.683334)
        data["peak_in_flight"] = 2
        with self.assertRaises(ValueError):
            probe.analyze(data)

    def test_matched_pair_and_mode_rejection(self):
        data = sample()
        data.update(attempts=90, submitted=90, max_in_flight=0, peak_in_flight=2,
                    pending_commands=0, admission_skips=0, registry_id="123",
                    vendor=123, product=456, width=1920, height=1080)
        data["rows"] = [{"index": i, "presented_s": 100.1 + i * 1001 / 60000}
                        for i in range(90)]
        old = probe.analyze(data)
        new = probe.analyze({**data, "max_in_flight": 2})
        self.assertEqual(probe.compare(old, new)["first_present_delta_ms"], 0)
        self.assertIsNone(probe.compare(old, new)["timing_delta_ms"]["gpu_ms"])
        self.assertEqual(probe.compare(old, new)["frame_pacing"]["candidate_minus_reference"]["p99_interval_ms"], 0)
        for row in data["rows"]:
            row["gpu_ms"] = 1.0
        complete_old = probe.analyze(data)
        for row in data["rows"]:
            row["gpu_ms"] = 0.75
        complete_new = probe.analyze(data)
        self.assertEqual(probe.compare(complete_old, complete_new)["timing_delta_ms"]["gpu_ms"],
                         {"median": -0.25, "p95": -0.25, "p99": -0.25})
        del data["rows"][0]["gpu_ms"]
        self.assertIsNone(probe.compare(complete_old, probe.analyze(data))["timing_delta_ms"]["gpu_ms"])
        with self.assertRaises(ValueError):
            probe.compare(old, probe.analyze({**data, "width": 1280}))

    def test_compare_rejects_incomplete(self):
        result = probe.analyze(sample())
        with self.assertRaises(ValueError):
            probe.compare(result, result)

    def test_unknown_refresh_is_not_60(self):
        data = sample()
        data["refresh"] = {"numerator": 0, "denominator": 0}
        with self.assertRaises(ValueError):
            probe.analyze(data)


def capture(start, gap=1/60, gpu=1.0):
    rows = []
    for i in range(90):
        stamp = start + 0.1 + i * gap
        rows.append(dict(index=i, presented_s=stamp, commit_s=stamp-0.01,
                         completed_s=stamp-0.005, prepare_ms=0.2, gpu_ms=gpu))
    return dict(schema=1, workload="windowed-clear-v1", attempts=90, submitted=90,
                started_s=start, queue_ready_s=start+0.01, same_display=True,
                command_errors=0, refresh_hz=60, refresh=dict(numerator=60, denominator=1),
                registry_id="123", vendor=3502, product=5621, width=1920, height=1080,
                max_in_flight=0, peak_in_flight=2, pending_commands=0, admission_skips=0,
                rows=rows)


class RepeatContract(unittest.TestCase):
    def test_repeat_summary(self):
        r = probe.summarize_series([capture(100, gpu=1), capture(200, gpu=3), capture(300, gpu=2)])
        self.assertEqual(r["run_count"], 3)
        self.assertEqual(r["timing_ms"]["gpu_ms"]["median"], {"min": 1.0, "median": 2.0, "max": 3.0})
        self.assertEqual(r["submitted"], {"min": 90, "median": 90, "max": 90})
        self.assertEqual(r["status"], "repeat-observation-not-qualification")

    def test_reject_invalid_series(self):
        a, b, c = [capture(n) for n in (100, 200, 300)]
        for bad in ([a, b], [a, b, copy.deepcopy(a)], [a, b, {**c, "max_in_flight": 2}],
                    [a, b, {**c, "width": 1280}], [a, b, {**c, "pending_commands": 1}],
                    [a, b, {**c, "registry_id": ""}]):
            with self.subTest(count=len(bad)), self.assertRaises(ValueError):
                probe.summarize_series(bad)

    def test_pair_and_series_reject_equal_invalid_identity(self):
        for key, value in (("registry_id", ""), ("registry_id", "0"), ("registry_id", "\u00b2"),
                           ("registry_id", "\u0661\u0662"), ("registry_id", str(2**64)),
                           ("registry_id", "9" * 100), ("vendor", True), ("product", 0),
                           ("width", -1), ("height", 2**32)):
            with self.subTest(key=key, value=value):
                data = capture(100)
                data[key] = value
                report = probe.analyze(data)
                with self.assertRaises(ValueError):
                    probe.compare(report, report)
                with self.assertRaises(ValueError):
                    probe.summarize_series([data, {**capture(200), key: value}, {**capture(300), key: value}])
        data = capture(100)
        data["registry_id"] = str(2**64 - 1)
        report = probe.analyze(data)
        self.assertEqual(probe.compare(report, report)["submitted_delta"], 0)

    def test_pair_and_series_report_admission_tradeoffs(self):
        reference = [capture(n) for n in (100, 200, 300)]
        candidate = [capture(n, gap=1/59) for n in (400, 500, 600)]
        for data in candidate:
            data.update(queue_ready_s=data["started_s"] + 0.008, submitted=88, admission_skips=2)
            data["rows"] = data["rows"][:88]
        pair = probe.compare(probe.analyze(reference[0]), probe.analyze(candidate[0]))
        self.assertEqual(pair["queue_ready_delta_ms"], -2)
        self.assertEqual(pair["submitted_delta"], -2)
        self.assertEqual(pair["admission_skips_delta"], 2)
        self.assertAlmostEqual(pair["event_rate_delta_hz"], -1, places=4)
        series = probe.compare_series(reference, candidate)
        for key in ("queue_ready_delta_ms", "submitted_delta", "admission_skips_delta"):
            self.assertEqual(series[key], {"min": pair[key], "median": pair[key], "max": pair[key]})
        self.assertAlmostEqual(series["event_rate_delta_hz"]["median"], -1, places=4)

    def test_missing_metric_not_zero(self):
        a, b, c = [capture(n) for n in (100, 200, 300)]
        del c["rows"][0]["gpu_ms"]
        r = probe.summarize_series([a, b, c])
        self.assertIsNone(r["timing_ms"]["gpu_ms"])
        self.assertEqual(r["timing_ms"]["prepare_ms"]["p95"]["median"], 0.2)

    def test_paired_series_reports_paired_deltas(self):
        reference = [capture(100, gpu=1), capture(200, gpu=3), capture(300, gpu=2)]
        candidate = [capture(400, gpu=2), capture(500, gpu=2), capture(600, gpu=2)]
        result = probe.compare_series(reference, candidate)
        self.assertEqual(result["pair_count"], 3)
        self.assertEqual(result["timing_delta_ms"]["gpu_ms"]["median"],
                         {"min": -1.0, "median": 0.0, "max": 1.0})
        self.assertEqual(result["interval_delta_ms"]["p99"],
                         {"min": 0.0, "median": 0.0, "max": 0.0})
        self.assertEqual(result["status"], "paired-repeat-observation-not-qualification")
        self.assertEqual(result["submitted_delta"], {"min": 0, "median": 0, "max": 0})

    def test_paired_series_rejects_incompatible_or_reused_captures(self):
        a, b, c = [capture(n) for n in (100, 200, 300)]
        d, e, f = [capture(n) for n in (400, 500, 600)]
        for bad in ([d, e], [d, e, copy.deepcopy(a)],
                    [{**d, "max_in_flight": 2}, {**e, "max_in_flight": 2},
                     {**f, "max_in_flight": 2}],
                    [{**d, "width": 1280}, {**e, "width": 1280}, {**f, "width": 1280}],
                    [d, e, {**f, "pending_commands": 1}]):
            with self.subTest(count=len(bad)), self.assertRaises(ValueError):
                probe.compare_series([a, b, c], bad)

    def test_paired_series_missing_timing_stays_unknown(self):
        reference = [capture(n) for n in (100, 200, 300)]
        candidate = [capture(n) for n in (400, 500, 600)]
        del candidate[2]["rows"][0]["gpu_ms"]
        result = probe.compare_series(reference, candidate)
        self.assertIsNone(result["timing_delta_ms"]["gpu_ms"])
        self.assertEqual(result["timing_delta_ms"]["prepare_ms"]["p95"]["median"], 0)

    def test_cli_rejects_nonfinite_output(self):
        with patch.object(sys, "argv", [probe.__file__, "unused.json"]), \
                patch.object(probe, "load", return_value={"metric": float("inf")}), \
                contextlib.redirect_stdout(io.StringIO()) as out, contextlib.redirect_stderr(io.StringIO()):
            with self.assertRaises(SystemExit) as stopped:
                probe.main()
            self.assertEqual(stopped.exception.code, 2)
            self.assertEqual(out.getvalue(), "")

    def test_paired_series_cli(self):
        with tempfile.TemporaryDirectory() as directory:
            paths = [Path(directory)/f"{i}.json" for i in range(6)]
            for i, path in enumerate(paths):
                path.write_text(json.dumps(capture(100 * (i+1))))
            args = [probe.__file__, str(paths[3]), "--repeat", str(paths[4]),
                    "--repeat", str(paths[5])]
            refs = [arg for path in paths[:3] for arg in ("--reference-repeat", str(path))]
            with patch.object(sys, "argv", args + refs), contextlib.redirect_stdout(io.StringIO()) as out:
                self.assertEqual(probe.main(), 0)
                self.assertEqual(json.loads(out.getvalue())["pair_count"], 3)
            for bad in (args + refs[:-2], [probe.__file__, str(paths[3]), *refs]):
                with patch.object(sys, "argv", bad), contextlib.redirect_stderr(io.StringIO()):
                    with self.assertRaises(SystemExit) as stopped:
                        probe.main()
                    self.assertEqual(stopped.exception.code, 2)

    def test_stage_timings_are_independent_and_optional(self):
        data = capture(100)
        values = {"drawable_acquire_ms": 0.4, "command_setup_ms": 0.2,
                  "post_setup_to_commit_ms": 0.3, "kernel_schedule_ms": 0.1,
                  "completion_lock_wait_ms": 0.05}
        for row in data["rows"]:
            row.update(values)
        report = probe.analyze(data)
        for key, value in values.items():
            self.assertEqual(report[key], {"samples": 90, "median": value, "p95": value, "p99": value})
        legacy = probe.analyze(capture(200))
        self.assertIsNone(legacy["kernel_schedule_ms"])
        self.assertIsNone(probe.compare(legacy, report)["timing_delta_ms"]["kernel_schedule_ms"])
        self.assertEqual(probe.compare(report, report)["timing_delta_ms"]["kernel_schedule_ms"]["p99"], 0)

    def test_stage_timing_series_preserves_partial_evidence(self):
        reference = [capture(n) for n in (100, 200, 300)]
        candidate = [capture(n) for n in (400, 500, 600)]
        for data in reference + candidate:
            for row in data["rows"]:
                row.update(kernel_schedule_ms=0.2, drawable_acquire_ms=0.5)
        for data in candidate:
            for row in data["rows"]:
                row["kernel_schedule_ms"] = 0.1
        del candidate[2]["rows"][0]["drawable_acquire_ms"]
        series = probe.summarize_series(candidate)
        self.assertIsNone(series["timing_ms"]["drawable_acquire_ms"])
        pair = probe.compare_series(reference, candidate)
        self.assertIsNone(pair["timing_delta_ms"]["drawable_acquire_ms"])
        self.assertEqual(pair["timing_delta_ms"]["kernel_schedule_ms"]["median"],
                         {"min": -0.1, "median": -0.1, "max": -0.1})

    def test_stage_timing_rejects_invalid_values(self):
        for value in (-1, True, "0.1", float("inf"), float("nan")):
            data = capture(100)
            data["rows"][0]["kernel_schedule_ms"] = value
            with self.subTest(value=value), self.assertRaises(ValueError):
                probe.analyze(data)

    def test_missing_presentation_rejected(self):
        a, b, c = [capture(n) for n in (100, 200, 300)]
        c["rows"][0]["presented_s"] = 0
        with self.assertRaises(ValueError):
            probe.summarize_series([a, b, c])

    def test_bounded_input_and_duplicate_keys(self):
        with tempfile.TemporaryDirectory() as d:
            p = Path(d)/"input.json"
            p.write_text('{"schema":1,'+json.dumps(capture(100))[1:])
            with self.assertRaises(ValueError):
                probe.load(p)
            p.write_bytes(b" "*(256*1024+1))
            with self.assertRaises(ValueError):
                probe.load(p)

    def test_repeat_cli(self):
        with tempfile.TemporaryDirectory() as d:
            paths = [Path(d)/f"{i}.json" for i in range(3)]
            for i, path in enumerate(paths):
                path.write_text(json.dumps(capture(100 * (i+1))))
            # Exercise the real argparse/main boundary without launching a
            # subprocess from fixture-derived filesystem paths.
            args = [probe.__file__, str(paths[0]), "--repeat", str(paths[1])]
            with patch.object(sys, "argv", args), contextlib.redirect_stderr(io.StringIO()) as stderr:
                with self.assertRaises(SystemExit) as stopped:
                    probe.main()
                self.assertEqual(stopped.exception.code, 2)
                self.assertIn("Invalid or incomplete", stderr.getvalue())

            with patch.object(sys, "argv", args + ["--repeat", str(paths[2])]), contextlib.redirect_stdout(
                    io.StringIO()) as stdout:
                self.assertEqual(probe.main(), 0)
                self.assertEqual(json.loads(stdout.getvalue())["run_count"], 3)

            with patch.object(sys, "argv", args + ["--reference", str(paths[2])]), contextlib.redirect_stderr(
                    io.StringIO()) as stderr:
                with self.assertRaises(SystemExit) as stopped:
                    probe.main()
                self.assertEqual(stopped.exception.code, 2)
                self.assertIn("not allowed with argument", stderr.getvalue())



if __name__ == "__main__":
    unittest.main()
