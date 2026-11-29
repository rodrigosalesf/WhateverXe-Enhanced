#!/usr/bin/env python3
"""Host qualification guard and matched-arm tests."""
import copy
from pathlib import Path
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1]/"tools"))
import e6_qualification as q


def fixture():
    profile = dict(built_in=True, vendor=3502, product=5621, width=1920, height=1080,
                   pixel_width=1920, pixel_height=1080, refresh_hz=60, icc_sha256="abc")
    return {"uuid":"test", "os_build":"25G342","errors":[],
            "profile":{"exit_code":0,"report":{"displays":[profile]}},
            "benchmark":{"exit_code":0,"report":{"device":"Intel test","results":[
                {"format":f,"status":"measured-offscreen","rows":[
                    {"pattern":p,"rmse":0.01,"distinct_red":256}
                    for p in ("gray","dark-gray","mixed-rgb","alpha-blend")]}
                for f in ("rgba8Unorm","rgb10a2Unorm","rgba16Float")]}}}


class Qualification(unittest.TestCase):
    def test_uuid(self):
        u = "C80E8A00-8DA0-3A61-AB8E-B42897E4D96D"
        line = f"60 org.b00t0x.WhateverXe (0.8.6) {u}"
        self.assertEqual(q.loaded_uuid(line), u)
        for value in ("", line+"\n"+line, "unrelated "+u):
            with self.assertRaises(ValueError):
                q.loaded_uuid(value)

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


if __name__ == "__main__":
    unittest.main()
