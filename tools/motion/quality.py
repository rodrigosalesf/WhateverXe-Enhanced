#!/usr/bin/env python3
"""Compare dropped luma frames with their ground truth and a blend control."""

import argparse
import csv
import math
from pathlib import Path
import statistics


def samples(path, size):
    with path.open("rb") as source:
        while frame := source.read(size):
            if len(frame) != size:
                raise ValueError(f"Truncated frame in {path}")
            yield frame


def mse(first, second):
    return sum((a - b) ** 2 for a, b in zip(first, second, strict=True)) / len(first)


def similarity(first, second, width, height):
    """Mean local SSIM, population statistics, non-overlapping 8x8 windows."""
    scores = []
    for y in range(0, height - 7, 8):
        for x in range(0, width - 7, 8):
            positions = [(y + row) * width + x + column for row in range(8) for column in range(8)]
            pairs = [(first[i], second[i]) for i in positions]
            ma = sum(a for a, _ in pairs) / 64
            mb = sum(b for _, b in pairs) / 64
            va = sum((a - ma) ** 2 for a, _ in pairs) / 64
            vb = sum((b - mb) ** 2 for _, b in pairs) / 64
            covariance = sum((a - ma) * (b - mb) for a, b in pairs) / 64
            c1, c2 = 2.55 ** 2, 7.65 ** 2
            scores.append((2 * ma * mb + c1) * (2 * covariance + c2)
                          / ((ma ** 2 + mb ** 2 + c1) * (va + vb + c2)))
    return statistics.mean(scores)


def metrics(truth, value, width, height):
    error = mse(truth, value)
    return error, 10 * math.log10(255 ** 2 / error) if error else "inf", similarity(truth, value, width, height)


def contact_sheet(path, width, height, truth, blend, motion):
    # Row 1: original, blend, WEX. Row 2: blank, blend error, WEX error.
    with path.open("xb") as image:
        image.write(f"P6\n{width * 3} {height * 2}\n255\n".encode())
        for frames in ((truth, blend, motion), (None, blend, motion)):
            for row in range(height):
                for frame in frames:
                    for i in range(row * width, (row + 1) * width):
                        if frames[0] is not None:
                            image.write(bytes((frame[i],) * 3))
                        elif frame is None:
                            image.write(b"\0\0\0")
                        else:
                            error = min(255, abs(frame[i] - truth[i]) * 6)
                            image.write(bytes((error, error // 4, 0)))


def compare(original, generated, width, height, output):
    output.mkdir()
    frames = samples(original, width * height)
    previous = next(frames)
    results = []
    for index, motion in enumerate(samples(generated, width * height)):
        truth = next(frames)
        following = next(frames)
        blend = bytes((a + b + 1) // 2 for a, b in zip(previous, following, strict=True))
        row = (index * 2 + 1, *metrics(truth, blend, width, height),
               *metrics(truth, motion, width, height))
        results.append(row)
        if index == 0:
            contact_sheet(output / "comparison.ppm", width, height, truth, blend, motion)
        previous = following
    if not results or next(frames, None) is not None:
        raise ValueError("Expected one generated frame for every odd source index")
    with (output / "quality.csv").open("x", newline="") as file:
        writer = csv.writer(file)
        writer.writerow(["source_index", "blend_mse", "blend_psnr_db", "blend_ssim",
                         "wex_mse", "wex_psnr_db", "wex_ssim"])
        writer.writerows(results)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("original", type=Path)
    parser.add_argument("generated", type=Path)
    parser.add_argument("width", type=int)
    parser.add_argument("height", type=int)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    if min(args.width, args.height) < 8:
        parser.error("SSIM requires dimensions of at least 8x8")
    compare(args.original, args.generated, args.width, args.height, args.output)
