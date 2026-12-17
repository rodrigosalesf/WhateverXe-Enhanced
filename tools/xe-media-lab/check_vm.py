#!/usr/bin/env python3
"""Verify staged observation and the independent H.264 software control."""

import json
from collections import Counter
import sys
from pathlib import Path

root = Path(sys.argv[1])
reports = [json.loads(path.read_text()) for path in root.glob("*/resultados.json")]
assert len(reports) == 5, "Expected five codec profiles"
assert all(report["inventory"]["registryStatus"] == 0 for report in reports)
rows = [trial for report in reports for trial in report["trials"]]
expected = {"vp9-p0", "vp9-p2", "vp9-p0-alt", "av1-8", "av1-10", "vp8", "h264", "hevc", "hevc-10"}
assert {row["case"] for row in rows} == expected
for name in ("vp9-p0", "vp9-p2", "av1-8", "av1-10", "vp8"):
    pair = [row for row in rows if row["case"] == name and row["selector"] == "builtin"
            and row["expectedFrames"] == 1 and row["policy"] == "required"]
    assert {row["registration"] for row in pair} == {"off", "request"}, pair
    assert all(row["creationStatus"] is not None for row in pair), pair
for name in ("h264", "hevc", "hevc-10"):
    software, = [row for row in rows if row["case"] == name and row["policy"] == "software"]
    assert software["result"] in {"software-exact-planes",
                                  "software-policy-exact-hardware-unreported"}, software
    assert software["comparedFrames"] == 10 and software["decoded"] == "10", software
    print(f"{name}: software policy, {software['comparedFrames']} exact Y/U/V frames,"
          f" hardware={software['firstHardware']}/{software['lastHardware']}")
for input_name in ("vp9-p0-alt-config.ivf", "vp9-p0-alt-split-config.ivf"):
    alternatives = [row for row in rows if row["input"] == input_name]
    assert {row["asynchronous"] for row in alternatives} == {0, 1}, alternatives
    assert all(row["creationStatus"] is not None for row in alternatives), alternatives
for name in sorted(expected):
    print(name, dict(Counter((row["policy"], row["creationStatus"], row["result"])
                             for row in rows if row["case"] == name)))
