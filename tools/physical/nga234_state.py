#!/usr/bin/env python3
"""Compare explicit captures of the Xe adapter's 216-byte runtime state offline."""

import argparse
import json
from pathlib import Path

STATE_SIZE = 216
STAGES = {0: "vertex", 2: "fragment", 3: "compute"}


def check_length(state):
    if len(state) != STATE_SIZE:
        raise ValueError(f"expected {STATE_SIZE} bytes, got {len(state)}")


def guard_result(state):
    """Model the state bytes checked by adapter UUID ACCABA30-ECCA-3225-BABC-C5640BB0759C.

    This excludes the caller's option and target checks and the backend output checks.
    """
    check_length(state)
    stage = int.from_bytes(state[:4], "little")
    if stage not in STAGES:
        return "unsupported-stage"
    expected = bytearray(state[:4]) + bytearray(STATE_SIZE - 4)
    expected[0xD7] = 1
    if stage in (0, 2):
        expected[0xD4] = 1
    if stage == 2:
        samples = int.from_bytes(state[0x68:0x6C], "little")
        if samples not in (1, 2, 4, 8):
            return "unsupported-fragment-sample-count"
        expected[0x68] = samples
    if stage == 3 and state[4:0xD7] == expected[4:0xD7] and state[0xD7] != 1:
        return "unsupported-compute-suffix"
    return "matched-state-template" if state == expected else f"unsupported-{STAGES[stage]}-state"


def compare(before, after):
    before_result, after_result = guard_result(before), guard_result(after)
    changed = [
        {"offset": offset, "before": left, "after": right, "xor": left ^ right}
        for offset, (left, right) in enumerate(zip(before, after))
        if left != right
    ]
    return {
        "before": before_result,
        "after": after_result,
        "before_stage": STAGES.get(int.from_bytes(before[:4], "little")),
        "after_stage": STAGES.get(int.from_bytes(after[:4], "little")),
        "changed_bits": sum(bin(row["xor"]).count("1") for row in changed),
        "changes": changed,
    }


def load_state(path, encoding):
    with path.open("rb") as stream:
        data = stream.read(4097 if encoding == "hex" else STATE_SIZE + 1)
    if encoding == "hex":
        if len(data) > 4096:
            raise ValueError("hex capture exceeds the input limit")
        data = bytes.fromhex(data.decode("ascii"))
    check_length(data)
    return data


def main():
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("--encoding", choices=("raw", "hex"), required=True)
    cli.add_argument("before", type=Path)
    cli.add_argument("after", type=Path)
    args = cli.parse_args()
    try:
        result = compare(load_state(args.before, args.encoding), load_state(args.after, args.encoding))
    except (OSError, ValueError) as exc:
        cli.exit(2, f"{exc}\n")
    print(json.dumps(result, indent=2))


if __name__ == "__main__":
    main()
