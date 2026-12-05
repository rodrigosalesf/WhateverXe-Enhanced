#!/usr/bin/env python3
"""Read-only E6 evidence decoder and deterministic 16-bit RGB test patterns."""
import argparse
import json
from pathlib import Path
import plist_safe
import struct
import sys
import zlib

MAX_INPUT = 16 * 1024 * 1024
# Named IORegistry schema property; this is not an authentication key.
ROUNDING_OBSERVED = "WEXE6RoundingObserved"
PROPERTIES = ("TGLPanelDepthLast", "TGLRetainedDepthLast", "WEXE6SpatialPlan",
              "WEXE6Display13Observed", "WEXE6RoundingPlan", ROUNDING_OBSERVED,
              "WEXE6ExperimentPlan", "WEXE6ExperimentObserved")
LIFECYCLE_KEYS = ("WEXBootResourceHookReady", "WEXDisplay13ShutdownReady",
                  "WEXBootResourceDecision")
MASK = 0xfc
SPATIAL6 = 0x50


def panel(edid):
    if (not isinstance(edid, bytes) or len(edid) < 128 or
            edid[:8] != b"\x00\xff\xff\xff\xff\xff\xff\x00" or sum(edid[:128]) % 256):
        return {"status": "invalid-base"}
    if edid[18:20] != b"\x01\x04" or not edid[20] & 0x80:
        return {"status": "unsupported-version-or-input"}
    code = (edid[20] >> 4) & 7
    manufacturer = int.from_bytes(edid[8:10], "big")
    letters = [(manufacturer >> shift) & 31 for shift in (10, 5, 0)]
    name = ("".join(chr(64 + x) for x in letters)
            if manufacturer < 0x8000 and all(1 <= x <= 26 for x in letters) else None)
    product = int.from_bytes(edid[10:12], "little")
    model = any(edid[i:i+5] in (b"\x00\x00\x00\xfe\x00", b"\x00\x00\x00\xfc\x00") and
                edid[i+5:i+18] == b"N156HGA-EA3\x0a\x20"
                for i in range(54, 109, 18))
    low = (edid[25] << 8) | edid[26]
    xy = [(edid[27+i]*4 + ((low >> (14-2*i)) & 3))/1024 for i in range(8)]
    reference = len(edid) == 128 and manufacturer == 0x0dae and product == 0x15f5 and model and edid[20] == 0x95
    return {"status": "advertised", "manufacturer": name,
            "product_code": product, "reference_panel": reference,
            "edid_gamma": None if edid[23] == 255 else (edid[23]+100)/100,
            "edid_xy": dict(zip(("rx", "ry", "gx", "gy", "bx", "by", "wx", "wy"), xy)),
            "interface_code": edid[20] & 15, "advertised_bpc": 4 + 2 * code if 0 < code < 7 else None,
            "physical_bpc": None, "frc": None}


def dither(value):
    if value == 0xffffffff:
        return {"status": "unavailable"}
    return {"status": "observed-word", "enabled": bool(value & 16),
            "target_code": (value >> 5) & 7, "type_code": (value >> 2) & 3,
            "spatial6_bits": value & MASK == SPATIAL6,
            "pixel_truncation_bit": bool(value & 0x100),
            "pipe_precision_bit": bool(value & 0x800000)}


def decode(key, data):
    widths = {"TGLPanelDepthLast": (5, "Q"), "TGLRetainedDepthLast": (7, "I"),
              "WEXE6SpatialPlan": (6, "I"), "WEXE6Display13Observed": (6, "I"),
              "WEXE6RoundingPlan": (4, "I"), ROUNDING_OBSERVED: (6, "I"),
              "WEXE6ExperimentPlan": (5, "I"), "WEXE6ExperimentObserved": (7, "I")}
    count, fmt = widths[key]
    if not isinstance(data, bytes) or len(data) != struct.calcsize("<" + fmt * count):
        return {"status": "unsupported-layout"}
    words = struct.unpack("<" + fmt * count, data)
    if key == "TGLPanelDepthLast":
        ddi, maximum, encoding, before, after = words
        if ddi > 1 or maximum not in (0, 6, 8, 10, 12, 14, 16):
            return {"status": "unsupported-layout"}
        return {"status": "timing-observation", "ddi": ddi, "advertised_bpc": maximum or None,
                "encoding": encoding, "requested_mask": before, "selected_mask": after}
    if key == "WEXE6SpatialPlan":
        schema, ddi, maximum, code, before, after = words
        if (schema != 1 or ddi > 1 or maximum != 6 or code != 2 or
                before == 0xffffffff or before & 0x08000800 or
                after != ((before & ~MASK) | SPATIAL6)):
            return {"status": "unsupported-layout"}
        return {"status": "plan-only", "ddi": ddi, "before": dither(before), "after": dither(after)}
    if key == "WEXE6RoundingPlan":
        schema, ddi, before, after = words
        if (schema != 1 or ddi > 1 or before == 0xffffffff or before & 0x08000800 or
                before & MASK != SPATIAL6 or after != before | 0x100):
            return {"status": "unsupported-layout"}
        return {"status": "plan-only", "ddi": ddi, "before": dither(before), "after": dither(after)}
    if key == "WEXE6ExperimentPlan":
        schema, ddi, trial, before, after = words
        valid = before != 0xffffffff and not before & 0x08000800 and before & MASK == SPATIAL6
        expected = (before | (4 if trial == 1 else 8)) if trial in (1, 3) and before & 0x100 else (
            before & ~0x100 if trial == 2 else None)
        if schema != 1 or ddi > 1 or not valid or after != expected:
            return {"status": "unsupported-layout"}
        return {"status": "plan-only", "ddi": ddi, "experiment": trial,
                "before": dither(before), "after": dither(after)}
    if key == "WEXE6ExperimentObserved":
        schema, ddi, pipe, trial, plan, live, match = words
        expected = {1: 0x154, 2: 0x50, 3: 0x158}.get(trial)
        def valid_word(word):
            return word != 0xffffffff and not word & 0x08000800 and word & 0x1fc == expected
        if (schema != 1 or ddi > 1 or pipe >= 3 or expected is None or
                not valid_word(plan) or match not in (0, 1) or
                bool(match) != (valid_word(live) and not ((live ^ plan) & 0x800000))):
            return {"status": "unsupported-layout"}
        return {"status": "conditional-readback", "ddi": ddi, "pipe": pipe,
                "experiment": trial, "plan": dither(plan), "live": dither(live),
                "reported_match": bool(match)}
    if key in ("WEXE6Display13Observed", ROUNDING_OBSERVED):
        schema, ddi, pipe, plan, live, match = words
        if schema != 1 or ddi > 1 or pipe >= 3 or match not in (0, 1):
            return {"status": "unsupported-layout"}
        # A spatial record may also include the separately requested rounding check.
        spatial = live != 0xffffffff and not live & 0x08000800 and live & MASK == SPATIAL6
        rounded = bool(live & plan & 0x100)
        retained_match = spatial and not ((live ^ plan) & 0x800100)
        if (plan & MASK != SPATIAL6 or plan & 0x08000800 or
                bool(match) != retained_match or
                (key == ROUNDING_OBSERVED and (not plan & 0x100 or (match and not rounded)))):
            return {"status": "unsupported-layout"}
        return {"status": "conditional-readback", "ddi": ddi, "pipe": pipe,
                "plan": dither(plan), "live": dither(live), "reported_match": bool(match)}
    ddi, pipe, link, before, after, msa_before, msa_after = words
    if ddi >= 9 or pipe >= 4:
        return {"status": "unsupported-layout"}
    return {"status": "retained-observation", "ddi": ddi, "pipe": pipe,
            "stream_code": (link >> 20) & 7, "before": dither(before), "after": dither(after),
            "msa_before_code": (msa_before >> 5) & 7, "msa_after_code": (msa_after >> 5) & 7}


def gamma_receipt(key, data):
    pre = key.startswith("N97FBPreGamma")
    count = 64 if pre else 128
    if not isinstance(data, bytes) or len(data) != count * 8:
        return {"status": "unsupported-layout"}
    r = struct.unpack("<" + "Q" * count, data)
    pipe = r[17] if pre else r[3]
    expected_key = (f"N97FBPreGammaPipe{pipe}UploadLast" if pre else
                    f"N97FBGammaUploadPipe{pipe}DataLast")
    if r[0] != 2 or pipe >= 3 or key != expected_key:
        return {"status": "unsupported-layout"}
    if pre:
        if any(r[i] not in (0, 1) for i in (3, 4, 11)):
            return {"status": "unsupported-layout"}
        return {"status": "conditional-upload-receipt", "pipe": pipe,
                "inputs": r[8], "outputs": r[9], "failures": r[10],
                "complete": r[3:5] == (1, 1) and r[8:12] == (35, 131, 0, 1)}
    if r[19] not in (0, 1) or r[24] not in (0, 1):
        return {"status": "unsupported-layout"}
    ready = r[24] == 1
    maxima = zeros = descents = last_samples = None
    if (r[105] > 0xffffffff or r[106] > r[105] or
            any(v > 0xffffffff for v in r[107:119])):
        return {"status": "unsupported-layout"}
    if ready:
        if r[19] != 1 or not r[20]:
            return {"status": "unsupported-layout"}
        maxima = list(r[80:89:3])
        zeros = list(r[81:89:3])
        descents = list(r[82:89:3])
        last_samples = list(r[47:80:16])
        if (any(v > 65535 for v in maxima) or any(v > 1024 for v in zeros) or
                any(v > 1023 for v in descents) or
                any(value > maxima[ch] for ch in range(3) for value in r[32+16*ch:48+16*ch])):
            return {"status": "unsupported-layout"}
    return {"status": "conditional-upload-receipt", "pipe": pipe,
            "data_writes": r[22], "nested": r[23], "table_ready": ready,
            "complete_table_receipt": (r[19:21] == (1, 1) and r[22:27] == (1024, 0, 1, 0, 0)),
            "mismatches": r[25], "overflow": r[26], "max_writes": r[105],
            "max_failure": r[106], "channel_maxima": maxima,
            "channel_zero_counts": zeros, "channel_descents": descents,
            "channel_last_samples": last_samples,
            "endpoint_original_slots": list(r[107:113]) if r[105] else None,
            "endpoint_actual_slots": list(r[113:119]) if r[105] else None,
            "endpoint_limitation": "Historical software slots; zero may mean unwritten or zero. No readback."}


def csc_receipt(r):
    def captured(indices):
        words = [r[i] for i in indices]
        return words if all(word < 0xffffffff for word in words) else None

    mode = captured((14,))
    return {"mode_raw": mode[0] if mode is not None else None,
            "pipe_enabled": bool(mode[0] & (1 << 31)) if mode is not None else None,
            "output_enabled": bool(mode[0] & (1 << 30)) if mode is not None else None,
            "pipe_coefficients_raw": captured(range(15, 21)),
            "output_coefficients_raw": captured(range(21, 27)),
            "output_pre_offsets_raw": captured((31, 32, 33)),
            "output_post_offsets_raw": captured((36, 34, 35)),
            "pipe_offsets_status": "not-captured"}


def scanout_receipt(key, data):
    """Decode existing bounded Display13 trace; never read indexed LUT ports."""
    if not isinstance(data, bytes) or len(data) != 512:
        return {"status": "unsupported-layout"}
    r = struct.unpack("<64Q", data)
    if (r[0] != 4 or r[45] >= 3 or not 1 <= r[1] <= 32 or
            key != f"N97FBColorScanoutPipe{r[45]}Sample{r[1]}"):
        return {"status": "unsupported-layout"}
    plane, gamma_mode, misc, link = r[4], r[13], r[30], r[43]
    fmt = {4: "RGB10A2-family", 8: "RGB8-family", 12: "RGB16-float-family"}
    if any(word > 0xffffffff or word == 0xffffffff for word in (plane, gamma_mode, misc, link)):
        return {"status": "unavailable"}
    size = r[7]
    dimensions_known = bool(plane & (1 << 31)) and size < 0xffffffff and not size & 0xe000e000
    return {"status": "conditional-scanout-sample", "sample": r[1], "pipe": r[45],
            "ddi": r[46] if r[46] < 7 else None,
            "plane_enabled": bool(plane & (1 << 31)),
            "plane_tiling_code": (plane >> 10) & 7,
            "plane_rgb_order_bit": bool(plane & (1 << 20)),
            "plane_stride_raw": r[6] if r[6] < 0xffffffff else None,
            "plane_surface_word_zero": (r[8] == 0) if r[8] < 0xffffffff else None,
            "plane_live_surface_word_zero": (r[9] == 0) if r[9] < 0xffffffff else None,
            "plane_width": (size & 8191) + 1 if dimensions_known else None,
            "plane_height": ((size >> 16) & 8191) + 1 if dimensions_known else None,
            "plane_format": fmt.get((plane >> 23) & 31, "other-or-unknown"),
            "pipe_output_bpc": {0: 8, 1: 10, 2: 6, 4: 12}.get((misc >> 5) & 7),
            "stream_bpc": {0: 8, 1: 10, 2: 6, 3: 12}.get((link >> 20) & 7)
                if link & (1 << 31) else None,
            "gamma_mode_raw": gamma_mode, "dither": dither(misc),
            "csc": csc_receipt(r),
            "limitation": "Historical sample; plane format is not WindowServer internal precision; "
                          "a zero surface word does not establish firmware ownership."}


BOOT_RESOURCE_TRACE_KEYS = tuple(f"WEXBootResourceTrace{i}" for i in range(1, 9))
RESOURCE_RECENT_KEY = "WEXBootResourceRecent"
ZERO_SCANOUT_RECENT_KEY = "WEXScanoutZeroRecent"


def boot_resource_receipt(key, data, *, recent=False):
    """Decode bounded historical resource metadata, not physical scanout."""
    if not isinstance(data, bytes) or len(data) != 112:
        return {"status": "unsupported-layout"}
    (schema, sample, boot, before, after, width, height, pitch, bpp,
     fmt, pipe_pitch, backing, admitted, converted) = struct.unpack("<14Q", data)
    if (schema != 1 or not 1 <= sample <= (2**63 - 1 if recent else 8) or
            key != f"WEXBootResourceTrace{sample}" or
            any(v not in (0, 1) for v in (boot, backing, admitted, converted)) or
            any(v > 0xffffffff for v in (before, after, fmt, pipe_pitch)) or
            width > 0xffff or height > 0xffff or bpp > 0xff or admitted > boot or
            converted > admitted or
            (converted and (not backing or before not in (2, 3) or after != 0 or
                            bpp != 4 or not width or not height or not pitch)) or
            (not converted and before != after)):
        return {"status": "unsupported-layout"}
    return {"status": "conditional-resource-recreation", "sample": sample,
            "boot_record_present": bool(boot), "tile_before": before, "tile_after": after,
            "width": width, "height": height, "pitch": pitch, "bytes_per_pixel": bpp,
            "format_raw": fmt, "pipe_pitch": pipe_pitch, "backing_equal": bool(backing),
            "admitted": bool(admitted), "converted": bool(converted),
            "limitation": "Historical CPU metadata; not a shutdown timestamp or live scanout proof."}


def recent_window(data, words, decode_slot, status, limitation):
    """Validate a fixed eight-slot window, rejecting inconsistent generations."""
    invalid = {"status": "unsupported-layout"}
    if not isinstance(data, bytes) or len(data) != (2 + 8 * words) * 8:
        return invalid
    schema, total = struct.unpack_from("<2Q", data)
    if schema != 1 or total > 2**63 - 1:
        return invalid
    expected = {(seq - 1) % 8: seq for seq in range(max(1, total - 7), total + 1)}
    records = []
    for slot in range(8):
        offset = (2 + slot * words) * 8
        raw = data[offset:offset + words * 8]
        if slot not in expected:
            if any(raw):
                return invalid
            continue
        row = decode_slot(expected[slot], raw)
        if row["status"] == "unsupported-layout":
            return invalid
        records.append(row)
    return {"status": status, "total": total, "overwritten": max(0, total - 8),
            "records": sorted(records, key=lambda row: row["sample"]),
            "limitation": limitation}


def recent_resource_receipt(data):
    return recent_window(data, 14, lambda seq, raw:
                         boot_resource_receipt(f"WEXBootResourceTrace{seq}", raw, recent=True),
                         "historical-resource-window",
                         "Most recent qualified resource recreations only; not a shutdown-frame or persistence guarantee.")


def zero_scanout_receipt(seq, raw):
    schema, sample, pipe, control, stride, size, programmed, live = struct.unpack("<8Q", raw)
    if (schema != 1 or sample != seq or pipe >= 3 or
            any(word > 0xffffffff for word in (control, stride, size)) or
            programmed > 2 or live > 2):
        return {"status": "unsupported-layout"}
    enabled = bool(control & (1 << 31)) if control != 0xffffffff else None
    dimensions = enabled and size < 0xffffffff and not size & 0xe000e000
    return {"status": "conditional-zero-scanout-sample", "sample": sample, "pipe": pipe,
            "plane_enabled": enabled,
            "plane_control_raw": control if control != 0xffffffff else None,
            "plane_tiling_code": (control >> 10) & 7 if control != 0xffffffff else None,
            "plane_stride_raw": stride if stride != 0xffffffff else None,
            "plane_size_raw": size if size != 0xffffffff else None,
            "plane_width": (size & 8191) + 1 if dimensions else None,
            "plane_height": ((size >> 16) & 8191) + 1 if dimensions else None,
            "plane_surface_word_zero": (programmed == 1) if programmed < 2 else None,
            "plane_live_surface_word_zero": (live == 1) if live < 2 else None}


def recent_zero_scanout_receipt(data):
    return recent_window(data, 8, zero_scanout_receipt, "historical-zero-scanout-window",
                         "Qualified queued returns to zero only; post-flush is not proof of a live latch or shutdown frame.")


def lifecycle_receipt(key, data):
    if key == ZERO_SCANOUT_RECENT_KEY:
        return recent_zero_scanout_receipt(data)
    if key == RESOURCE_RECENT_KEY:
        return recent_resource_receipt(data)
    if key in BOOT_RESOURCE_TRACE_KEYS:
        return boot_resource_receipt(key, data)
    if key in LIFECYCLE_KEYS[:2] and type(data) is bool:
        return {"status": "hook-installation-receipt", "ready": data}
    if key == LIFECYCLE_KEYS[2] and isinstance(data, bytes) and len(data) == 20:
        seen, surface, tile, admitted, converted = struct.unpack("<5I", data)
        if seen == 1 and admitted in (0, 1) and converted in (0, 1) and converted <= admitted:
            return {"status": "conditional-boot-decision", "surface_word_zero":
                    (surface == 0) if surface < 0xffffffff else None,
                    "original_tile": tile if tile < 0xffffffff else None,
                    "admitted": bool(admitted), "converted": bool(converted)}
    return {"status": "unsupported-layout"}


def scanout_history(rows):
    """Summarize decoded historical identities, never infer a shutdown frame."""
    histories = []
    for pipe in range(3):
        samples = {}
        conflicts = set()
        for row in rows:
            if row.get("status") != "conditional-scanout-sample" or row.get("pipe") != pipe:
                continue
            index = row["sample"]
            if index in samples and samples[index] != row:
                conflicts.add(index)
            samples[index] = row
        if not samples:
            continue
        indices = sorted(samples)
        result = {"pipe": pipe, "status": "ambiguous" if conflicts else "historical-only",
                  "sample_indices": indices, "missing_indices": sorted(set(range(1, indices[-1]+1)) - samples.keys()),
                  "conflicting_indices": sorted(conflicts), "sample_limit_reached": indices[-1] == 32}
        for field, name in (("plane_surface_word_zero", "programmed"), ("plane_live_surface_word_zero", "live")):
            result[name + "_zero_count"] = None if conflicts else sum(
                row.get(field) is True for row in samples.values())
            result[name + "_unknown_count"] = None if conflicts else sum(
                row.get(field) is None for row in samples.values())
        histories.append(result)
    return histories


SCANOUT_PROPERTY_NAMES = frozenset(f"N97FBColorScanoutPipe{p}Sample{n}"
                                   for p in range(3) for n in range(1, 33))
GAMMA_PROPERTY_NAMES = frozenset(f"N97FB{kind}Pipe{pipe}{suffix}"
                                 for pipe in range(3) for kind, suffix in
                                 (("PreGamma", "UploadLast"), ("GammaUpload", "DataLast")))


def analyze(raw):
    if len(raw) > MAX_INPUT:
        raise ValueError("oversize plist")
    roots = plist_safe.loads(raw)
    if not isinstance(roots, list):
        raise ValueError("expected ioreg list")
    found = {key: [] for key in PROPERTIES}
    panels = []
    gamma = []
    scanout = []
    lifecycle = []
    stack = list(roots)
    seen = 0
    while stack:
        node = stack.pop()
        seen += 1
        if seen > 100000 or not isinstance(node, dict):
            raise ValueError("invalid registry tree")
        for key in PROPERTIES:
            if key in node:
                found[key].append(decode(key, node[key]))
        for key, value in node.items():
            if (key in LIFECYCLE_KEYS or key in BOOT_RESOURCE_TRACE_KEYS or
                    key in (RESOURCE_RECENT_KEY, ZERO_SCANOUT_RECENT_KEY)):
                lifecycle.append({"property": key, **lifecycle_receipt(key, value)})
            if key in SCANOUT_PROPERTY_NAMES:
                scanout.append({"property": key, **scanout_receipt(key, value)})
            if key in GAMMA_PROPERTY_NAMES:
                gamma.append({"property": key, **gamma_receipt(key, value)})
            if key == "IODisplayEDID" or key in ("TGLWEGPort0DDCBase", "TGLWEGPort1DDCBase"):
                panels.append({"property": key, **panel(value)})
        children = node.get("IORegistryEntryChildren", [])
        if not isinstance(children, list):
            raise ValueError("invalid children")
        stack.extend(children)
    return {"schema": 3, "panels": panels, "observations": found, "gamma_receipts": gamma,
            "scanout_receipts": scanout, "scanout_history": scanout_history(scanout),
            "lifecycle_receipts": lifecycle,
            "limitations": ["EDID describes advertised link depth, not native panel depth or FRC.",
                            "Records are conditional and may be stale; no atomic live hardware claim.",
                            "Plan-only is not proof of native consumption; absent records are unknown.",
                            "No serials, registry identities or raw EDID exported."]}


def chunk(kind, data):
    return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))


def pattern(width, height):
    if not 256 <= width <= 4096 or not 60 <= height <= 2160:
        raise ValueError("unsupported pattern size")
    rows = []
    for y in range(height):
        band = min(5, y * 6 // height)
        row = bytearray(b"\x00")
        for x in range(width):
            v = x * 65535 // (width - 1)
            dark = v // 8
            rgb = ((v, v, v), (dark, dark, dark), (v, 0, 0),
                   (0, v, 0), (0, 0, v), (dark, v // 3, v))[band]
            row.extend(struct.pack(">3H", *rgb))
        rows.append(row)
    return (b"\x89PNG\r\n\x1a\n" +
            chunk(b"IHDR", struct.pack(">2I5B", width, height, 16, 2, 0, 0, 0)) +
            chunk(b"sRGB", b"\x00") + chunk(b"IDAT", zlib.compress(b"".join(rows))) +
            chunk(b"IEND", b""))


def quantization_model():
    """Idealized uniform RGB code-space ramp, not a device measurement."""
    result = []
    for internal in (6, 8, 10, 16):
        steps = (1 << internal) - 1
        for method in ("nearest", "truncate"):
            errors = []
            codes = set()
            for value in range(65536):
                first = (value*steps + 32767)//65535
                target = (first*63 + (steps//2 if method == "nearest" else 0))//steps
                codes.add(target)
                errors.append(target/63 - value/65535)
            result.append({"internal_bpc": internal, "output_bpc": 6, "method": method,
                           "codes": len(codes), "mean_signed_error": sum(errors)/len(errors),
                           "rmse": (sum(e*e for e in errors)/len(errors))**0.5})
    return {"status": "simulation-only", "model": "uniform encoded RGB; no ICC, LUT, FRC or hardware dither",
            "results": result}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    sub = parser.add_subparsers(dest="action", required=True)
    inspect = sub.add_parser("inspect")
    inspect.add_argument("snapshot", type=Path)
    generate = sub.add_parser("pattern")
    generate.add_argument("output", type=Path)
    generate.add_argument("--width", type=int, default=1920)
    generate.add_argument("--height", type=int, default=1080)
    sub.add_parser("quantization")
    args = parser.parse_args()
    try:
        if args.action == "inspect":
            with args.snapshot.open("rb") as stream:
                raw = stream.read(MAX_INPUT + 1)
            print(json.dumps(analyze(raw), indent=2))
        elif args.action == "quantization":
            print(json.dumps(quantization_model(), indent=2))
        else:
            data = pattern(args.width, args.height)
            with args.output.open("xb") as stream:
                stream.write(data)
            print("Created 16-bit RGB sRGB input pattern; output precision is not certified.")
    except (OSError, ValueError, TypeError, OverflowError, RecursionError):
        parser.exit(2, "Display probe stopped: invalid input or unavailable output.\n")


if __name__ == "__main__":
    sys.exit(main())
