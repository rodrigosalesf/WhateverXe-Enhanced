"""Contract tests for the archive campaign's evidence gate (no GPU required)."""

import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

import campaign


def log(pid, phases, seeds):
    result = []
    values = iter(seeds)
    for phase in phases:
        row = {"event": phase, "pid": pid}
        if phase == "readback":
            row.update(checkedWords=128, seed=next(values))
        result.append(row)
    return result


def positive():
    return {
        "write": log(112, ["device", "create", "add", "serialize", "serialized",
                           "strict-positive", "readback", "pass"], [19]),
        "read": log(113, ["device", "reopen", "strict-positive", "readback", "pass"], [19]),
        "miss": log(114, ["device", "reopen", "strict-positive", "readback", "strict-negative",
                          "strict-negative-rejected", "readback", "pass"], [19, 91]),
    }


class CampaignTests(unittest.TestCase):
    def run_positive(self, rows, mutate=None):
        def mock_launch(out, _registry, mode):
            archive = out / "cache.metalar"
            if mode == "write":
                archive.write_bytes(b"sample evidence")
            if mutate == mode:
                archive.write_bytes(b"changed sample evidence")
            return 0, rows[mode]

        with tempfile.TemporaryDirectory() as tmp, patch.object(campaign, "launch", mock_launch):
            campaign.run(Path(tmp), "0x2123", "positive")

    def test_three_fresh_processes_and_positive_and_negative_readback(self):
        self.run_positive(positive())

    def test_writer_count_required(self):
        rows = positive()
        rows["write"][-2]["checkedWords"] = 1
        with self.assertRaisesRegex(ValueError, "writer readback"):
            self.run_positive(rows)

    def test_missing_entry_must_be_rejected_under_strict_option(self):
        rows = positive()
        rows["miss"].pop(5)
        with self.assertRaisesRegex(ValueError, "miss did not complete"):
            self.run_positive(rows)

    def test_reused_pid_cannot_certify_reopen(self):
        rows = positive()
        for event in rows["read"]:
            event["pid"] = rows["write"][0]["pid"]
        with self.assertRaisesRegex(ValueError, "independent process IDs"):
            self.run_positive(rows)

    def test_archive_must_remain_immutable_after_reader(self):
        with self.assertRaisesRegex(ValueError, "read modified"):
            self.run_positive(positive(), mutate="read")

    def test_expected_negative_matches_boundary_domain_and_code(self):
        def blocked(domain, code):
            return 1, [
                {"event": "device"}, {"event": "create"},
                {"event": "error", "domain": domain, "code": code},
            ]

        with tempfile.TemporaryDirectory() as tmp:
            out = Path(tmp)
            with patch.object(campaign, "launch", return_value=blocked("MTLBinaryArchiveDomain", 4)):
                campaign.run(out, "0x123", "blocked-create")
            with patch.object(campaign, "launch", return_value=blocked("unrelated", 4)):
                with self.assertRaisesRegex(ValueError, "unexpected archive creation error"):
                    campaign.run(out, "0x123", "blocked-create")


if __name__ == "__main__":
    unittest.main()
