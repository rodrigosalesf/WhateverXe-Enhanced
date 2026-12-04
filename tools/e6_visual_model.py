#!/usr/bin/env python3
"""Ideal code-space dithering model; never programs a display or estimates flicker perception."""
import json
import math


def distribution(code, source_max, target_max, samples):
    """Adjacent target levels and nearest integer number of high samples."""
    if (type(code) is not int or type(source_max) is not int or
            type(target_max) is not int or type(samples) is not int or
            not 1 <= source_max <= 65535 or not 1 <= target_max <= 65535 or
            not 1 <= samples <= 64 or not 0 <= code <= source_max):
        raise ValueError("invalid quantization input")
    lo, remainder = divmod(code * target_max, source_max)
    hi = min(lo + 1, target_max)
    high = (2 * remainder * samples + source_max) // (2 * source_max)
    return lo, hi, high


def luminance(code, maximum):
    # Idealized reference transfer function, not a measured panel EOTF.
    return (code / maximum) ** 2.2


def model():
    rows = []
    for bits in (8, 10, 16):
        source_max = (1 << bits) - 1
        for samples in (1, 4, 16):
            total = dark_total = highlight_total = amplitude = 0.0
            dark_count = highlight_count = 0
            flat = descending = max_step = 0
            run = longest = 1
            previous = None
            codes = set()
            for code in range(source_max + 1):
                lo, hi, high = distribution(code, source_max, 63, samples)
                low_l, high_l = luminance(lo, 63), luminance(hi, 63)
                avg = ((samples - high) * low_l + high * high_l) / samples
                error = avg - luminance(code, source_max)
                total += error * error
                if code * 8 <= source_max:
                    dark_total += error * error
                    dark_count += 1
                if code * 8 >= source_max * 7:
                    highlight_total += error * error
                    highlight_count += 1
                if 0 < high < samples:
                    amplitude = max(amplitude, high_l - low_l)
                mean = lo * samples + (hi - lo) * high
                codes.add(mean)
                if previous is not None:
                    step = mean - previous
                    flat += int(step == 0)
                    descending += int(step < 0)
                    max_step = max(max_step, step)
                    run = run + 1 if step == 0 else 1
                    longest = max(longest, run)
                previous = mean
            rows.append({"source_bits": bits, "samples": samples,
                         "mean_code_levels": len(codes),
                         "linear_light_rmse": math.sqrt(total / (source_max + 1)),
                         "dark_linear_light_rmse": math.sqrt(dark_total / dark_count),
                         "highlight_linear_light_rmse": math.sqrt(highlight_total / highlight_count),
                         "flat_transitions": flat, "longest_flat_run": longest,
                         "descending_transitions": descending,
                         "max_mean_code_step_units": max_step,
                         "mean_code_step_denominator": samples,
                         "max_sample_luminance_span": amplitude})
    return {"schema": 1, "status": "simulation-only", "target_bits": 6,
            "transfer": "ideal-gamma-2.2", "rows": rows,
            "limitations": ["Equal-weight spatial or temporal samples only; no real pixel pattern, response time or flicker threshold.",
                            "Average luminance is not a measurement of physical panel or GPU support.",
                            "Flat runs and steps refer to ideal mean codes, not visible bands or actual LUT entries.",
                            "No display, ICC, GPU or power policy changes."]}


if __name__ == "__main__":
    print(json.dumps(model(), indent=2, allow_nan=False))
