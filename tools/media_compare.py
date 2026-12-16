"""Choose a bounded window from calibration, then measure held-out runs."""

import re
import statistics
import subprocess
import sys

# Baseline, coupled pair, split pair with two/three outputs, width-aware pair.
VARIANTS = [
    ("-quad", 3),
    ("-quad-pair", 3),
    ("-quad-split-pair", 2),
    ("-quad-split-pair", 3),
    ("-tuned-quad-split-pair", 2),
    ("-tuned-quad-split", 2),
]


def measure(gpu, variant, count, check):
    suffix, depth = variant
    command = [
        "/usr/bin/time",
        "-l",
        "./probe",
        "--video709-software" + suffix,
        gpu,
        str(count),
        str(depth),
        "nv12",
        "check" if check else "timed",
        "clips/h264-1920x1080-60.mov",
    ]
    result = subprocess.run(
        command, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, timeout=120
    )
    print(variant, result.stdout, flush=True)
    result.check_returncode()
    record = re.search(
        r"^PASS VT (software|unconfirmed) .* seconds=([0-9.eE+-]+) ", result.stdout, re.M
    )
    if not record:
        raise ValueError("missing VT observation")
    return float(record[2]) * 1000 / count, record[1]


def main(gpu):
    policy = None
    samples = {key: [] for key in VARIANTS}

    def run(key, count, check=False):
        nonlocal policy
        elapsed, selection = measure(gpu, key, count, check)
        if policy is not None and policy != selection:
            raise ValueError("inconsistent decoder evidence")
        policy = selection
        return elapsed

    for key in VARIANTS:
        run(key, 17, True)
    for order in (VARIANTS, VARIANTS[::-1], VARIANTS[3:] + VARIANTS[:3]):
        for key in order:
            samples[key].append(run(key, 60))
    # Prefer less output storage within 3% of the lowest median.
    medians = {key: statistics.median(v) for key, v in samples.items()}
    shortlist = [k for k in medians if medians[k] <= min(medians.values()) * 1.03]
    chosen = min(shortlist, key=lambda k: (k[1], medians[k]))
    print("calibration", medians, "selected", chosen)
    for values in samples.values():
        values.clear()
    for offset in (0, 2, 4):
        for key in VARIANTS[offset:] + VARIANTS[:offset]:
            samples[key].append(run(key, 300))
    for key, values in samples.items():
        print(
            "ms/frame",
            key,
            values,
            "mean",
            statistics.mean(values),
            "median",
            statistics.median(values),
            "sd",
            statistics.pstdev(values),
        )
    print("selected stability ms/frame (checked)", chosen, run(chosen, 1000, True))


if __name__ == "__main__":
    main(sys.argv[1])
