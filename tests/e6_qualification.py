#!/usr/bin/env python3
"""Host qualification guard and matched-arm tests."""
import contextlib
import copy
import io
import signal
import plistlib
import struct
from unittest.mock import patch
from pathlib import Path
import sys
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1]/"tools"))
import e6_qualification as q


def fixture():
    profile = dict(built_in=True, vendor=3502, product=5621, width=1920, height=1080,
                   pixel_width=1920, pixel_height=1080, refresh_hz=60, icc_sha256="a" * 64)
    return {"schema":1, "arm":"e6-off", "uuid":"C80E8A00-8DA0-3A61-AB8E-B42897E4D96D",
            "flags":[], "os_build":"25G342", "errors":[], "benchmark_status":"requested",
            "hardware_policy_status":"not-requested", "display":{"observations":{}},
            "profile":{"exit_code":0,"report":{"schema":1,"status":"user-space-observation",
                                              "displays":[profile]}},
            "benchmark":{"exit_code":0,"report":{"schema":2,"status":"offscreen-only",
                "width":4096,"height":4,"device":"Intel test",
                "device_identity":{"location":"built-in","number":0},"results":[
                {"format":f,"status":"measured-offscreen","rows":[
                    {"pattern":p,"rmse":0.01,"distinct_red":256,
                     "bias":0.001,"max_error":0.02,"red_reversals":0}
                    for p in ("gray","dark-gray","mixed-rgb","alpha-blend")]}
                for f in ("rgba8Unorm","rgb10a2Unorm","rgba16Float")]}}}


class Qualification(unittest.TestCase):
    def test_command_rejects_relative_executable(self):
        with patch.object(q.checked_exec, "_run") as run:
            for args in ([], ["swiftc"], ["./probe"], "swiftc", [None], ["/bin/sh"], ["/usr/bin/xcrun", "clang"], ["/usr/sbin/sysctl", "-w", "kern.bootargs=x"]):
                with self.assertRaises(ValueError):
                    q.cmd(args)
            run.assert_not_called()
            q.cmd(["/usr/bin/kmutil", "showloaded"], timeout=5)
            run.assert_called_once_with(["/usr/bin/kmutil", "showloaded"],
                                        capture_output=True, timeout=5, check=False)

    def test_unknown_swift_probe_rejected_before_execution(self):
        with tempfile.TemporaryDirectory() as directory:
            with patch.object(q.checked_exec, "swift_probe") as run:
                with self.assertRaises(ValueError):
                    q.swift("../other", directory)
                run.assert_not_called()

    def test_memory_checkpoint_binds_observation_to_same_boot_and_config(self):
        uuid = fixture()["uuid"]
        metadata = {"uuid": uuid, "boot_session_sha256": "a"*64,
                    "bootargs_sha256": "b"*64, "os_build": "25G342"}
        series = {"schema": "wex-memory-registry-series-v1",
                  "samples": [{"capture_status": "ok"}, {"capture_status": "capture-failed"}]}
        with tempfile.TemporaryDirectory() as directory:
            output = Path(directory)/"early"
            with patch.object(q, "memory_identity", return_value=metadata), \
                 patch.object(q.memory, "collect_registry_series", return_value=series) as collect:
                report = q.memory_checkpoint(uuid, "early", output)
                collect.assert_called_once_with(180, 10)
            self.assertEqual(report["status"], "partial-observation")
            self.assertEqual(report["identity"], metadata)
            self.assertEqual(report["phase"], "early")
            self.assertEqual(report["hardware_verdict"], "UNASSESSED")
            self.assertEqual(report["successful_captures"], 1)
            self.assertEqual(q.json.loads((output/"checkpoint.json").read_text()), report)
            self.assertEqual((output.stat().st_mode & 0o777), 0o700)
            with patch.object(q, "memory_identity", side_effect=[metadata, dict(metadata, bootargs_sha256="c"*64)]), \
                 patch.object(q.memory, "collect_registry_series", return_value=series):
                with self.assertRaises(ValueError):
                    q.memory_checkpoint(uuid, "late", Path(directory)/"changed")
            self.assertFalse((Path(directory)/"changed").exists())

    def test_memory_checkpoint_identity_hashes_configuration(self):
        uuid = fixture()["uuid"]
        with patch.object(q, "checkpoint_identity", return_value=(uuid, "a"*64)), \
             patch.object(q, "successful", side_effect=[b"-wex-e6-spatial private=example", b"25G342"]):
            result = q.memory_identity(uuid)
        self.assertEqual(result["bootargs_sha256"], q.hashlib.sha256(b"-wex-e6-spatial private=example").hexdigest())
        self.assertNotIn("private=example", q.json.dumps(result))

    def test_uuid(self):
        u = "C80E8A00-8DA0-3A61-AB8E-B42897E4D96D"
        line = f"60 org.b00t0x.WhateverXe (0.8.6) {u}"
        self.assertEqual(q.loaded_uuid(line), u)
        for value in ("", line+"\n"+line, "unrelated "+u):
            with self.assertRaises(ValueError):
                q.loaded_uuid(value)

    def test_policy_receipts(self):
        state = {"spatial6_bits": True, "pixel_truncation_bit": True, "pipe_precision_bit": False}
        row = {"status": "conditional-readback", "reported_match": True,
               "ddi": 0, "pipe": 0, "plan": state, "live": dict(state)}
        observations = {"WEXE6Display13Observed": [row],
                        "WEXE6RoundingObserved": [copy.deepcopy(row)]}
        display = {"observations": observations}
        self.assertEqual(q.policy_status(display, "e6-trunc"), "conditional-match")
        self.assertEqual(q.policy_status(display, "e6-off"), "not-requested")
        observations["WEXE6RoundingObserved"][0]["pipe"] = 1
        self.assertEqual(q.policy_status(display, "e6-trunc"), "ambiguous")
        observations["WEXE6RoundingObserved"][0]["pipe"] = 0
        observations["WEXE6RoundingObserved"][0]["live"]["pixel_truncation_bit"] = False
        self.assertEqual(q.policy_status(display, "e6-trunc"), "unconfirmed")
        del observations["WEXE6RoundingObserved"]
        self.assertEqual(q.policy_status(display, "e6-trunc"), "missing")
        self.assertEqual(q.policy_status(display, "e6-spatial"), "conditional-match")

    def test_experimental_arms(self):
        for arm, trial, word, flags in (
                ("e6-st1", 1, 0x154, [q.FLAGS[i] for i in (0, 1, 4)]),
                ("e6-round", 2, 0x50, [q.FLAGS[i] for i in (0, 5)]),
                ("e6-st2", 3, 0x158, [q.FLAGS[i] for i in (0, 1, 4, 7)])):
            self.assertTrue(q.flags_match(arm, flags))
            self.assertFalse(q.flags_match(arm, flags + [q.FLAGS[6]]))
            self.assertTrue(q.flags_match(arm, flags + [q.FLAGS[3], q.FLAGS[6]]))
            other = q.FLAGS[4] if trial == 2 else q.FLAGS[5]
            self.assertFalse(q.flags_match(arm, flags + [other]))
            row = q.probe.decode("WEXE6ExperimentObserved", struct.pack("<7I", 1, 0, 0, trial, word, word, 1))
            report = {"observations": {"WEXE6ExperimentObserved": [row]}}
            self.assertEqual(q.policy_status(report, arm), "conditional-match")
            self.assertEqual(q.policy_status(report, "e6-round" if trial == 1 else "e6-st1"), "unconfirmed")
            for invalid in (not row["plan"]["pipe_precision_bit"], 0, None):
                altered = copy.deepcopy(report)
                altered["observations"]["WEXE6ExperimentObserved"][0]["live"]["pipe_precision_bit"] = invalid
                self.assertEqual(q.policy_status(altered, arm), "unconfirmed")
            row["live"]["type_code"] = 3
            self.assertEqual(q.policy_status(report, arm), "unconfirmed")
        self.assertFalse(q.flags_match("e6-st1", [q.FLAGS[i] for i in (0, 1, 4, 7)]))
        self.assertFalse(q.flags_match("e6-st2", [q.FLAGS[i] for i in (0, 1, 7)]))
        a, b = fixture(), fixture()
        b["flags"] = [q.FLAGS[8]]
        self.assertEqual(q.compare(a, b)["status"], "incomparable")
        a, b = fixture(), fixture()
        a["flags"] = [q.FLAGS[3]]
        b["flags"] = [q.FLAGS[3], q.FLAGS[6]]
        self.assertEqual(q.compare(a, b)["status"], "incomparable")

    def test_saved_report_precision_at_comparison_boundary(self):
        for arm, flags, keys in (
                ("e6-st1", [q.FLAGS[i] for i in (0, 1, 4)], ["WEXE6ExperimentObserved"]),
                ("e6-spatial", [q.FLAGS[0]], ["WEXE6Display13Observed"]),
                ("e6-trunc", [q.FLAGS[i] for i in (0, 1)],
                 ["WEXE6Display13Observed", "WEXE6RoundingObserved"])):
            before, after = fixture(), fixture()
            if arm == "e6-st1":
                receipt = q.probe.decode(keys[0], struct.pack("<7I", 1, 0, 0, 1, 0x154, 0x154, 1))
            else:
                state = {"spatial6_bits": True, "pixel_truncation_bit": True, "pipe_precision_bit": False}
                receipt = {"status": "conditional-readback", "reported_match": True,
                           "ddi": 0, "pipe": 0, "plan": dict(state), "live": dict(state)}
            after.update(arm=arm, flags=flags, hardware_policy_status="conditional-match")
            after["display"]["observations"] = {key: [copy.deepcopy(receipt)] for key in keys}
            self.assertEqual(q.compare(before, after)["status"], "matched-offscreen-comparison")
            for key in keys:
                for side, invalid in (("live", True), ("plan", 0), ("live", None)):
                    altered = copy.deepcopy(after)
                    altered["display"]["observations"][key][0][side]["pipe_precision_bit"] = invalid
                    self.assertEqual(q.compare(before, altered)["status"], "incomparable",
                                     (arm, key, side, invalid))

    def test_hybrid_evidence_from_registry_records(self):
        observed = "WEXE6ExperimentObserved"
        planned = "WEXE6ExperimentPlan"

        def status(arm, entries):
            return q.policy_status(q.probe.analyze(plistlib.dumps(entries)), arm)

        def sample(trial, word, pipe, live, match):
            return {observed: struct.pack("<7I", 1, 0, pipe, trial, word, live, match)}

        for arm, trial, word, peer in (("e6-st1", 1, 0x01800154, 0x01800158),
                                       ("e6-st2", 3, 0x01800158, 0x01800154)):
            plan = {planned: struct.pack("<5I", 1, 0, trial, 0x01800150, word)}

            self.assertEqual(status(arm, [plan]), "missing")
            good = sample(trial, word, 0, word, 1)
            self.assertEqual(status(arm, [plan, good]), "conditional-match")
            self.assertEqual(status(arm, [good, sample(trial, word, 1, word, 1)]), "ambiguous")
            # Spatial, the other hybrid, temporal-only, different rounding,
            # different pipe precision and an unreadable register.
            for live in (0x01800150, peer, 0x0180015c, word ^ 0x100,
                         word ^ 0x800000, 0xffffffff):
                for claimed_match in (0, 1):
                    with self.subTest(arm=arm, live=live, match=claimed_match):
                        self.assertEqual(status(arm, [plan, sample(trial, word, 0, live, claimed_match)]),
                                         "unconfirmed")
            self.assertEqual(status(arm, [sample(4, word, 0, word, 1)]), "unconfirmed")

    def test_rpe_flags_are_not_silently_omitted(self):
        flags = ["-wex-e6-spatial", "-wex-e6-trunc", "-wex-e6-st1", "-wex-e6-st2"]
        rpe = "-wex-e6-rps-rpe"
        self.assertIn(rpe, q.FLAGS)
        self.assertFalse(q.flags_match("e6-st2", flags + [rpe]))
        self.assertTrue(q.flags_match("e6-st2", flags + [rpe, "-wex-e6-rps-response"]))
        a, b = fixture(), fixture()
        a["flags"] = ["-wex-e6-rps-response"]
        b["flags"] = a["flags"] + [rpe]
        self.assertEqual(q.compare(a, b)["status"], "incomparable")

    def test_shutdown_checkpoint_persists_only_selected_evidence(self):
        u = "C80E8A00-8DA0-3A61-AB8E-B42897E4D96D"
        boot = "12345678-1234-1234-1234-123456789ABC"
        key = "WEXScanoutZeroRecent"
        raw = plistlib.dumps([{key: struct.pack("<66Q", 1, 0, *([0] * 64)),
                               "PrivateUnrelatedProperty": "not for export"}])
        def answer(args, timeout=30):
            if args[-1] == "showloaded":
                return f"60 org.b00t0x.WhateverXe (0.8.6) {u}".encode()
            if args[-1] == "kern.bootsessionuuid":
                return boot.encode()
            if args[-1] == "kern.bootargs":
                return b"-wex-display13-trace private-arg=secret"
            if args[-1] == "-buildVersion":
                return b"25G342"
            return raw if args[-1] == key else plistlib.dumps([])
        with tempfile.TemporaryDirectory() as directory:
            out = Path(directory)/"checkpoint"
            with patch.object(q, "successful", side_effect=answer), patch.object(q, "swift") as swift:
                report = q.shutdown_checkpoint(u, out)
                swift.assert_not_called()
            saved = (out/"checkpoint.json").read_text()
            self.assertEqual(q.json.loads(saved), report)
            self.assertEqual(report["uuid"], u)
            self.assertEqual(report["status"], "partial-checkpoint")
            self.assertEqual(report["flags"], ["-wex-display13-trace"])
            self.assertNotIn(boot, saved)
            self.assertNotIn("secret", saved)
            self.assertNotIn("PrivateUnrelatedProperty", saved)
            self.assertEqual((out.stat().st_mode & 0o777), 0o700)
            self.assertEqual(((out/"checkpoint.json").stat().st_mode & 0o777), 0o600)
            with patch.object(q, "successful", side_effect=answer):
                with self.assertRaises(FileExistsError):
                    q.shutdown_checkpoint(u, out)
            self.assertEqual((out/"checkpoint.json").read_text(), saved)

    def test_shutdown_checkpoint_rejects_wrong_or_changed_identity(self):
        u = "C80E8A00-8DA0-3A61-AB8E-B42897E4D96D"
        other = "12345678-1234-1234-1234-123456789ABC"
        for identity in ((other, other), (u, other)):
            with self.subTest(identity=identity), tempfile.TemporaryDirectory() as directory:
                out = Path(directory)/"checkpoint"
                values = iter(identity)
                def answer(args, timeout=30):
                    if args[-1] == "showloaded":
                        return f"60 org.b00t0x.WhateverXe (0.8.6) {next(values)}".encode()
                    if args[-1] == "kern.bootsessionuuid":
                        return other.encode()
                    if args[-1] == "kern.bootargs":
                        return b"-wex-display13-trace"
                    if args[-1] == "-buildVersion":
                        return b"25G342"
                    return plistlib.dumps([])
                with patch.object(q, "successful", side_effect=answer):
                    with self.assertRaises(ValueError):
                        q.shutdown_checkpoint(u, out)
                self.assertFalse(out.exists())

    def test_shutdown_log_matches_boot_session_and_rejects_invalid_markers(self):
        boot = "12345678-1234-1234-1234-123456789ABC"
        checkpoint = {"schema": 1, "status": "checkpoint-captured",
                      "uuid": "C80E8A00-8DA0-3A61-AB8E-B42897E4D96D",
                      "flags": ["-wex-display13-trace"],
                      "boot_session_sha256": q.hashlib.sha256(boot.encode()).hexdigest()}
        def log(marker, phase, session=boot, cached=1, seq=12, pipe=0,
                ctl="84001000", stride="0000000f", size="0437077f", programmed=1, live=0, result="00000000"):
            return {"bootUUID": session, "processImagePath": "/kernel",
                    "eventMessage": f"WhateverXe: igfx @ WEX shutdown phase v1 marker={marker} "
                    f"phase={phase} result={result} cached={cached} seq={seq} pipe={pipe} "
                    f"ctl={ctl} stride={stride} size={size} programmedZero={programmed} liveZero={live}"}
        first, second, third = log(1, 1), log(2, 2), log(3, 3, result="00001234")
        unknown = log(4, 1, cached=2, seq=0, pipe=3, ctl="ffffffff",
                      stride="ffffffff", size="ffffffff", programmed=2, live=2)
        foreign = log(5, 1, session="00000000-0000-0000-0000-000000000001")
        malformed = log(6, 1, pipe=3)
        nonkernel = dict(log(7, 1), processImagePath="/usr/bin/other")
        report = q.recover_shutdown_markers(checkpoint, [third, first, second, first, unknown,
                                                         foreign, malformed, nonkernel])
        self.assertEqual(report["status"], "matched-phase-markers")
        self.assertEqual([row["marker"] for row in report["markers"]], [1, 2, 3, 4])
        self.assertEqual(report["markers"][2]["native_result"], 0x1234)
        self.assertIsNone(report["markers"][3]["cached_scanout"])
        self.assertEqual(report["rejected"], 2)
        self.assertEqual(report["foreign_or_unknown_boot"], 1)
        self.assertNotIn(boot, q.json.dumps(report))
        self.assertEqual(q.recover_shutdown_markers(checkpoint, [first, log(1, 2)])["status"],
                         "ambiguous-markers")
        self.assertEqual(q.recover_shutdown_markers(checkpoint, [foreign])["status"], "no-matched-markers")
        self.assertEqual(q.recover_shutdown_markers(checkpoint, [])["status"], "no-matched-markers")
        with self.assertRaises(ValueError):
            q.recover_shutdown_markers(dict(checkpoint, boot_session_sha256="invalid"), [])

    def test_checkpoint_sync_failure_does_not_publish_partial_file(self):
        with tempfile.TemporaryDirectory() as directory:
            out = Path(directory)/"checkpoint"
            with patch.object(q.os, "fsync", side_effect=OSError("sync failed")):
                with self.assertRaises(OSError):
                    q.write_checkpoint(out, {"schema": 1})
            self.assertFalse((out/"checkpoint.json").exists())
            self.assertFalse((out/".checkpoint.tmp").exists())
            self.assertFalse(out.exists())
            q.write_checkpoint(out, {"schema": 1})
            self.assertEqual(q.json.loads((out/"checkpoint.json").read_text()), {"schema": 1})

    def test_checkpoint_invalid_json_leaves_destination_retryable(self):
        with tempfile.TemporaryDirectory() as directory:
            out = Path(directory)/"checkpoint"
            with self.assertRaises(ValueError):
                q.write_checkpoint(out, {"value": float("nan")})
            self.assertFalse(out.exists())

    def test_checkpoint_directory_sync_failure_preserves_published_receipt(self):
        for failure in (2, 3):
            with self.subTest(failure=failure), tempfile.TemporaryDirectory() as directory:
                out = Path(directory)/"checkpoint"
                calls = 0
                real_sync = q.os.fsync

                def sync(fd):
                    nonlocal calls
                    calls += 1
                    if calls == failure:
                        raise OSError("directory sync failed")
                    real_sync(fd)

                with patch.object(q.os, "fsync", side_effect=sync):
                    with self.assertRaises(OSError):
                        q.write_checkpoint(out, {"schema": 1})
                self.assertEqual(q.json.loads((out/"checkpoint.json").read_text()), {"schema": 1})
                with self.assertRaises(FileExistsError):
                    q.write_checkpoint(out, {"schema": 2})

    def test_checkpoint_session_query_is_read_only(self):
        command = ["/usr/sbin/sysctl", "-n", "kern.bootsessionuuid"]
        with patch.object(q.checked_exec, "_run") as run:
            q.cmd(command, timeout=5)
            with self.assertRaises(ValueError):
                q.cmd(["/usr/sbin/sysctl", "-w", "kern.bootsessionuuid=x"])
            run.assert_called_once_with(command, capture_output=True, timeout=5, check=False)

    def test_metadata_collection_does_not_run_gpu_benchmark(self):
        u = "C80E8A00-8DA0-3A61-AB8E-B42897E4D96D"
        answers = [f"60 org.b00t0x.WhateverXe (0.8.6) {u}".encode(), b"", b"25G342"]
        with tempfile.TemporaryDirectory() as directory:
            out = Path(directory)/"receipt"
            with patch.object(q, "successful", side_effect=answers), patch.object(q, "snapshot", return_value={}), patch.object(q, "swift", return_value={"exit_code": 0, "report": {}}) as swift, patch.object(q.probe, "pattern", return_value=b"fixture"):
                report = q.collect(u, "e6-off", out)
            self.assertEqual([call.args[0] for call in swift.call_args_list], ["e6_color_profile"])
            self.assertEqual(report["benchmark_status"], "not-run")
            self.assertTrue((out/"report.json").is_file())

    def test_cancelled_registry_query_stops_collection(self):
        with patch.object(q, "successful", side_effect=q.checked_exec.Cancelled(signal.SIGINT)) as query:
            with self.assertRaises(q.checked_exec.Cancelled):
                q.snapshot_keys(["first", "later"])
            self.assertEqual(query.call_count, 1)

    def test_cancelled_collect_stops_before_later_stages(self):
        u = "C80E8A00-8DA0-3A61-AB8E-B42897E4D96D"
        for phase, expected_calls in (("display", 0), ("os_build", 0), ("profile", 1), ("benchmark", 2)):
            with self.subTest(phase=phase), tempfile.TemporaryDirectory() as directory:
                out = Path(directory)/"receipt"
                cancel = q.checked_exec.Cancelled(signal.SIGTERM)
                ok = {"exit_code": 0, "report": {}}
                answers = [f"60 org.b00t0x.WhateverXe (0.8.6) {u}".encode(), b"",
                           cancel if phase == "os_build" else b"25G342"]
                with patch.object(q, "successful", side_effect=answers), patch.object(
                        q, "snapshot", return_value={}, side_effect=cancel if phase == "display" else None
                ), patch.object(q, "swift", side_effect=[
                        cancel if phase == "profile" else ok,
                        cancel if phase == "benchmark" else ok]) as swift, patch.object(q.probe, "pattern") as pattern:
                    with self.assertRaises(q.checked_exec.Cancelled):
                        q.collect(u, "e6-off", out, run_offscreen=True)
                    self.assertEqual(swift.call_count, expected_calls)
                    pattern.assert_not_called()
                    self.assertFalse(out.exists())
                answers = [f"60 org.b00t0x.WhateverXe (0.8.6) {u}".encode(), b"", b"25G342"]
                with patch.object(q, "successful", side_effect=answers), patch.object(
                        q, "snapshot", return_value={}
                ), patch.object(q, "swift", return_value=ok), patch.object(q.probe, "pattern", return_value=b"fixture"):
                    q.collect(u, "e6-off", out)
                self.assertTrue((out/"report.json").is_file())
                self.assertEqual((out/"ramp.png").read_bytes(), b"fixture")

    def test_collect_preserves_existing_receipt(self):
        u = "C80E8A00-8DA0-3A61-AB8E-B42897E4D96D"
        answers = [f"60 org.b00t0x.WhateverXe (0.8.6) {u}".encode(), b""]
        with tempfile.TemporaryDirectory() as directory:
            out = Path(directory)/"receipt"
            out.mkdir()
            receipt = out/"report.json"
            receipt.write_text("original")
            with patch.object(q, "successful", side_effect=answers), patch.object(
                    q, "snapshot"
            ) as snapshot, patch.object(q, "swift") as swift:
                with self.assertRaises(FileExistsError):
                    q.collect(u, "e6-off", out, run_offscreen=True)
                snapshot.assert_not_called()
                swift.assert_not_called()
            self.assertEqual(receipt.read_text(), "original")

    def test_cli_preserves_cancellation_exit_status(self):
        u = "C80E8A00-8DA0-3A61-AB8E-B42897E4D96D"
        argv = ["e6_qualification.py", "collect", "--expected-uuid", u,
                "--arm", "e6-off", "--out", "unused"]
        for signum in (signal.SIGINT, signal.SIGTERM):
            with self.subTest(signum=signum), patch.object(sys, "argv", argv), patch.object(
                    q, "collect", side_effect=q.checked_exec.Cancelled(signum)
            ), contextlib.redirect_stderr(io.StringIO()) as stderr:
                self.assertEqual(q.main(), 128 + signum)
                self.assertIn("cancelled", stderr.getvalue())

    def test_merge_receipts(self):
        base = {"panels": [], "gamma_receipts": [], "scanout_receipts": [], "lifecycle_receipts": [],
                "observations": {key: [] for key in q.probe.PROPERTIES}}
        second = copy.deepcopy(base)
        third = copy.deepcopy(base)
        row = {"status": "conditional-readback", "ddi": 0}
        second["observations"]["WEXE6Display13Observed"] = [row]
        third["observations"]["WEXE6Display13Observed"] = [row]
        third["gamma_receipts"] = [{"status": "conditional-upload-receipt"}]
        merged = q.merge_snapshots([base, second, third])
        self.assertEqual(merged["observations"]["WEXE6Display13Observed"], [row])
        self.assertEqual(len(merged["gamma_receipts"]), 1)

    def test_scanout_anchors_reach_decoder(self):
        anchors = [f"N97FBColorScanoutPipe{pipe}Sample1" for pipe in range(3)]
        empty = plistlib.dumps([])
        seen = []

        def registry(args):
            self.assertEqual(args[:-1], ["/usr/sbin/ioreg", "-a", "-r", "-d", "1", "-k"])
            key = args[-1]
            seen.append(key)
            if key in q.probe.LIFECYCLE_KEYS:
                return plistlib.dumps([{key: True}]) if key != "WEXBootResourceDecision" else empty
            if key not in anchors:
                return empty
            pipe = anchors.index(key)
            node = {}
            for sample in (1, 32):
                words = [0] * 64
                words[0], words[1], words[45] = 4, sample, pipe
                node[f"N97FBColorScanoutPipe{pipe}Sample{sample}"] = struct.pack("<64Q", *words)
            return plistlib.dumps([node])

        with patch.object(q, "successful", side_effect=registry):
            display = q.snapshot()
        self.assertEqual([key for key in seen if "ColorScanout" in key], anchors)
        self.assertEqual(display["query_errors"], [])
        self.assertEqual([key for key in seen if key in q.probe.LIFECYCLE_KEYS], list(q.probe.LIFECYCLE_KEYS))
        self.assertEqual(len(display["lifecycle_receipts"]), 2)
        self.assertEqual(len(display["scanout_history"]), 3)
        self.assertEqual({(row["pipe"], row["sample"]) for row in display["scanout_receipts"]},
                         {(pipe, sample) for pipe in range(3) for sample in (1, 32)})
        with patch.object(q.checked_exec, "_run") as run:
            for key in anchors:
                q.cmd(["/usr/sbin/ioreg", "-a", "-r", "-d", "1", "-k", key])
            self.assertEqual(run.call_count, 3)
            for key in ("N97FBColorScanoutPipe3Sample1", "N97FBColorScanoutPipe0Sample2",
                        "N97FBColorScanoutPipe0Sample1;whoami"):
                with self.assertRaises(ValueError):
                    q.cmd(["/usr/sbin/ioreg", "-a", "-r", "-d", "1", "-k", key])
            self.assertEqual(run.call_count, 3)
            for key in q.probe.LIFECYCLE_KEYS:
                q.cmd(["/usr/sbin/ioreg", "-a", "-r", "-d", "1", "-k", key])
            self.assertEqual(run.call_count, 6)

    def test_recent_zero_scanout_window_anchor(self):
        key = "WEXScanoutZeroRecent"
        seen = []
        payload = plistlib.dumps([{key: struct.pack("<66Q", 1, 0, *([0] * 64))}])

        def registry(args):
            seen.append(args[-1])
            return payload if args[-1] == key else plistlib.dumps([])

        with patch.object(q, "successful", side_effect=registry):
            display = q.snapshot()
        self.assertEqual(seen.count(key), 1)
        self.assertEqual(display["query_errors"], [])
        self.assertEqual(display["lifecycle_receipts"][0]["status"], "historical-zero-scanout-window")
        with patch.object(q.checked_exec, "_run") as run:
            prefix = ["/usr/sbin/ioreg", "-a", "-r", "-d", "1", "-k"]
            q.cmd(prefix + [key])
            with self.assertRaises(ValueError):
                q.cmd(prefix + [key + "1"])
            self.assertEqual(run.call_count, 1)

    def test_recent_resource_window_anchor(self):
        key = "WEXBootResourceRecent"
        seen = []
        payload = plistlib.dumps([{key: struct.pack("<114Q", 1, 0, *([0] * 112))}])

        def registry(args):
            seen.append(args[-1])
            return payload if args[-1] == key else plistlib.dumps([])

        with patch.object(q, "successful", side_effect=registry):
            display = q.snapshot()
        self.assertEqual(seen.count(key), 1)
        self.assertEqual(display["query_errors"], [])
        self.assertEqual(display["lifecycle_receipts"][0]["status"], "historical-resource-window")
        with patch.object(q.checked_exec, "_run") as run:
            prefix = ["/usr/sbin/ioreg", "-a", "-r", "-d", "1", "-k"]
            q.cmd(prefix + [key])
            with self.assertRaises(ValueError):
                q.cmd(prefix + [key + "1"])
            self.assertEqual(run.call_count, 1)

    def test_resource_trace_anchor_reaches_decoder(self):
        anchor = "WEXBootResourceTrace1"
        seen = []
        words = [1, 1, 0, 3, 3, 1920, 1080, 7680, 4, 0xc0, 7680, 1, 0, 0]
        last = list(words)
        last[1] = 8
        payload = plistlib.dumps([{
            anchor: struct.pack("<14Q", *words),
            "WEXBootResourceTrace8": struct.pack("<14Q", *last),
        }])

        def registry(args):
            seen.append(args[-1])
            return payload if args[-1] == anchor else plistlib.dumps([])

        with patch.object(q, "successful", side_effect=registry):
            display = q.snapshot()
        self.assertEqual([key for key in seen if key.startswith("WEXBootResourceTrace")], [anchor])
        self.assertEqual(display["query_errors"], [])
        self.assertEqual({row["sample"] for row in display["lifecycle_receipts"]
                          if row["status"] == "conditional-resource-recreation"}, {1, 8})
        with patch.object(q.checked_exec, "_run") as run:
            prefix = ["/usr/sbin/ioreg", "-a", "-r", "-d", "1", "-k"]
            q.cmd(prefix + [anchor])
            for key in ("WEXBootResourceTrace2", "WEXBootResourceTrace9", anchor + ";id"):
                with self.assertRaises(ValueError):
                    q.cmd(prefix + [key])
            self.assertEqual(run.call_count, 1)

    def test_snapshot_preserves_good_queries(self):
        raw = plistlib.dumps([{"WEXE6Display13Observed": bytes.fromhex(
            "010000000000000000000000500180015001800101000000")}])
        with patch.object(q, "successful", side_effect=[b"", b"not a plist", raw]):
            display = q.snapshot_keys(["absent", "malformed", "observed"])
        self.assertEqual(display["empty_queries"], ["absent"])
        self.assertEqual(display["query_errors"][0]["key"], "malformed")
        self.assertTrue(display["observations"]["WEXE6Display13Observed"])
        self.assertEqual(q.policy_status(display, "e6-spatial"), "conditional-match")
        self.assertEqual(q.policy_status(display, "e6-trunc"), "missing")

    def test_compare(self):
        a = fixture()
        b = copy.deepcopy(a)
        self.assertEqual(q.compare(a,b)["status"], "matched-offscreen-comparison")
        b["profile"]["report"]["displays"][0]["icc_sha256"] = "different"
        self.assertEqual(q.compare(a,b)["status"], "incomparable")
        b = copy.deepcopy(a)
        b["os_build"] = "other"
        self.assertEqual(q.compare(a,b)["status"], "incomparable")
        b = copy.deepcopy(a)
        b["benchmark"]["report"]["results"].pop()
        self.assertEqual(q.compare(a,b)["status"], "incomparable")
        b = copy.deepcopy(a)
        b["errors"] = [{"stage":"display"}]
        self.assertEqual(q.compare(a,b)["status"], "incomparable")

    def test_invalid_comparison_metadata(self):
        for key, value in (("uuid", "test"), ("uuid", None), ("schema", True),
                           ("arm", "unknown"), ("flags", [q.FLAGS[0]]),
                           ("flags", [q.FLAGS[2]]*2), ("flags", ["unknown"]),
                           ("errors", None), ("os_build", 123),
                           ("benchmark_status", "not-run"), ("hardware_policy_status", "missing")):
            with self.subTest(key=key, value=value):
                a = fixture()
                a[key] = value
                self.assertEqual(q.compare(a, copy.deepcopy(a))["status"], "incomparable")
        a = fixture()
        b = copy.deepcopy(a)
        b["uuid"] = "C80E8A00-8DA0-3A61-AB8E-B42897E4D96E"
        self.assertEqual(q.compare(a, b)["status"], "matched-offscreen-comparison")

    def test_comparison_requires_conditional_policy_receipt(self):
        a = fixture()
        b = copy.deepcopy(a)
        b.update(arm="e6-spatial", flags=[q.FLAGS[0]], hardware_policy_status="conditional-match")
        self.assertEqual(q.compare(a, b)["status"], "incomparable")
        state = {"spatial6_bits": True, "pipe_precision_bit": False}
        b["display"]["observations"]["WEXE6Display13Observed"] = [
            {"status":"conditional-readback", "ddi":0, "pipe":0,
             "reported_match":True, "plan":state, "live":dict(state)}]
        self.assertEqual(q.compare(a, b)["status"], "matched-offscreen-comparison")
        for key, value in (("ddi", None), ("ddi", True), ("ddi", 2), ("pipe", -1), ("pipe", 3)):
            with self.subTest(key=key, value=value):
                malformed = copy.deepcopy(b)
                malformed["display"]["observations"]["WEXE6Display13Observed"][0][key] = value
                self.assertEqual(q.compare(a, malformed)["status"], "incomparable")
        b["display"]["observations"]["WEXE6Display13Observed"][0]["reported_match"] = False
        self.assertEqual(q.compare(a, b)["status"], "incomparable")

    def test_comparison_requires_exact_payload_schema(self):
        a = fixture()
        b = copy.deepcopy(a)
        b["profile"]["report"]["schema"] = True
        self.assertEqual(q.compare(a, b)["status"], "incomparable")
        b = copy.deepcopy(a)
        b["benchmark"]["report"]["width"] = 4096.0
        self.assertEqual(q.compare(a, b)["status"], "incomparable")

    def test_compare_rejects_equal_invalid_display_metadata(self):
        for key, value in (("built_in", 1), ("vendor", 0), ("product", True),
                           ("width", 0), ("height", -1), ("pixel_width", "1920"),
                           ("pixel_height", 2**32), ("refresh_hz", 0),
                           ("refresh_hz", True), ("refresh_hz", float("nan")),
                           ("refresh_hz", float("inf")), ("icc_sha256", "abc"),
                           ("icc_sha256", "g" * 64)):
            with self.subTest(key=key, value=value):
                a = fixture()
                a["profile"]["report"]["displays"][0][key] = value
                self.assertEqual(q.compare(a, copy.deepcopy(a))["status"], "incomparable")
        for value in (None, [], "bad"):
            a = fixture()
            a["profile"] = value
            self.assertEqual(q.compare(a, copy.deepcopy(a))["status"], "incomparable")
        a = fixture()
        a["profile"]["report"] = None
        self.assertEqual(q.compare(a, copy.deepcopy(a))["status"], "incomparable")

    def test_compare_display_mode_and_topology(self):
        a = fixture()
        rows = a["profile"]["report"]["displays"]
        rows.append(dict(rows[0], built_in=False, vendor=1234, product=5678))
        b = copy.deepcopy(a)
        other = b["profile"]["report"]["displays"]
        other.reverse()
        other[1]["refresh_hz"] = 60.0
        other[1]["icc_sha256"] = "A" * 64
        self.assertEqual(q.compare(a, b)["status"], "matched-offscreen-comparison")
        for key, value in (("refresh_hz", 59.94), ("width", 1280),
                           ("pixel_width", 3840), ("icc_sha256", "b" * 64)):
            changed = copy.deepcopy(b)
            changed["profile"]["report"]["displays"][1][key] = value
            self.assertEqual(q.compare(a, changed)["status"], "incomparable")
        other.pop()
        self.assertEqual(q.compare(a, b)["status"], "incomparable")

    def test_compare_alpha_metrics(self):
        a, b = fixture(), fixture()
        row = b["benchmark"]["report"]["results"][0]["rows"][3]
        row.update(bias=-0.002, max_error=0.03, red_reversals=2)
        result = q.compare(a, b)
        self.assertEqual(result["status"], "matched-offscreen-comparison")
        delta = next(row for row in result["differences"]
                     if row["format"] == "rgba8Unorm" and row["pattern"] == "alpha-blend")
        self.assertAlmostEqual(delta["bias_delta"], -0.003)
        self.assertAlmostEqual(delta["max_error_delta"], 0.01)
        self.assertEqual(delta["red_reversals_delta"], 2)

    def test_compare_rejects_invalid_blend_evidence(self):
        a = fixture()
        for key, value in (("bias", float("nan")), ("bias", 0.02), ("bias", True),
                           ("max_error", 0.005), ("max_error", 1.01),
                           ("red_reversals", -1), ("red_reversals", 4096),
                           ("red_reversals", True)):
            with self.subTest(key=key, value=value):
                b = copy.deepcopy(a)
                b["benchmark"]["report"]["results"][0]["rows"][3][key] = value
                self.assertEqual(q.compare(a, b)["status"], "incomparable")
        for key in ("bias", "max_error", "red_reversals"):
            b = copy.deepcopy(a)
            del b["benchmark"]["report"]["results"][0]["rows"][3][key]
            self.assertEqual(q.compare(a, b)["status"], "incomparable")
        for key, value in (("schema", 1), ("width", 2048), ("height", 8),
                           ("status", "unavailable")):
            b = copy.deepcopy(a)
            b["benchmark"]["report"][key] = value
            self.assertEqual(q.compare(b, b)["status"], "incomparable")

    def test_compare_requires_unique_built_in_gpu_identity(self):
        a, b = fixture(), fixture()
        self.assertEqual(q.compare(a, b)["status"], "matched-offscreen-comparison")
        b["benchmark"]["report"]["device_identity"]["number"] = 1
        self.assertEqual(q.compare(a, b)["status"], "incomparable")
        for identity in (None, {}, {"location":"external","number":0},
                         {"location":"built-in","number":True},
                         {"location":"built-in","number":2}):
            with self.subTest(identity=identity):
                b = fixture()
                b["benchmark"]["report"]["device_identity"] = identity
                self.assertEqual(q.compare(b, b)["status"], "incomparable")
        b = fixture()
        del b["benchmark"]["report"]["device_identity"]
        self.assertEqual(q.compare(b, b)["status"], "incomparable")

    def test_compare_rejects_invalid_metrics(self):
        a = fixture()
        for value in (float("nan"), float("inf"), -0.1, True):
            b = copy.deepcopy(a)
            b["benchmark"]["report"]["results"][0]["rows"][0]["rmse"] = value
            self.assertEqual(q.compare(a,b)["status"], "incomparable")
        b = copy.deepcopy(a)
        b["benchmark"]["report"]["results"][0]["rows"].append(
            copy.deepcopy(b["benchmark"]["report"]["results"][0]["rows"][0]))
        self.assertEqual(q.compare(a,b)["status"], "incomparable")
        b = copy.deepcopy(a)
        b["benchmark"]["report"]["results"][0]["rows"][0]["pattern"] = "unknown"
        self.assertEqual(q.compare(a,b)["status"], "incomparable")
        b = copy.deepcopy(a)
        b["flags"] = ["-wex-display13-trace"]
        self.assertEqual(q.compare(a,b)["status"], "incomparable")
        b["flags"] = ["-wex-e6-rps-response"]
        self.assertEqual(q.compare(a,b)["status"], "incomparable")


if __name__ == "__main__":
    unittest.main()
