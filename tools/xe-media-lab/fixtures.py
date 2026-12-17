#!/usr/bin/env python3
"""Build a small, independent software oracle and byte-identical remux controls."""

import argparse
import hashlib
import json
import struct
import tempfile
import subprocess
from pathlib import Path

WIDTH, HEIGHT, RATE, FRAMES = 96, 64, 10, 10
CASES = {
    "h264": ("h264", 8, "libx264", ["-preset", "fast", "-bf", "0"]),
    "hevc": ("hevc", 8, "libx265", ["-tag:v", "hvc1", "-x265-params", "pools=none:frame-threads=1:log-level=error:bframes=0"]),
    "hevc-10": ("hevc", 10, "libx265", ["-tag:v", "hvc1", "-x265-params", "pools=none:frame-threads=1:log-level=error:bframes=0"]),
    "vp9-p0": ("vp9", 8, "libvpx-vp9", ["-profile:v", "0", "-lag-in-frames", "0", "-auto-alt-ref", "0"]),
    "vp9-p0-alt": ("vp9", 8, "libvpx-vp9", ["-profile:v", "0", "-b:v", "150k", "-lag-in-frames", "15", "-auto-alt-ref", "1"]),
    "vp9-p2": ("vp9", 10, "libvpx-vp9", ["-profile:v", "2", "-lag-in-frames", "0", "-auto-alt-ref", "0"]),
    "av1-8": ("av1", 8, "libaom-av1", ["-cpu-used", "8", "-lag-in-frames", "0"]),
    "av1-10": ("av1", 10, "libaom-av1", ["-cpu-used", "8", "-lag-in-frames", "0"]),
    "vp8": ("vp8", 8, "libvpx", ["-lag-in-frames", "0", "-auto-alt-ref", "0"]),
}


def run(*args):
    return subprocess.check_output(args, timeout=90)


def ffmpeg(*args):
    return run("ffmpeg", "-hide_banner", "-loglevel", "error", "-xerror", "-nostdin", *args)


def probe(path):
    return json.loads(run(
        "ffprobe", "-v", "error", "-select_streams", "v:0", "-show_streams", "-show_packets",
        "-show_data_hash", "sha256", "-show_entries",
        "stream=codec_name,profile,width,height,pix_fmt:packet=data_hash,flags", "-of", "json", path,
    ))


def digest(data):
    return hashlib.sha256(data).hexdigest()


def boxes(data):
    cursor = 0
    while cursor < len(data):
        size, name = struct.unpack_from(">I4s", data, cursor)
        if size < 8 or size > len(data) - cursor:
            raise ValueError(f"Invalid fixture MP4 box {name!r}")
        yield name, data[cursor + 8:cursor + size]
        cursor += size


def config_from_mp4(path, tag, atom):
    data = path.read_bytes()
    for name in [b"moov", b"trak", b"mdia", b"minf", b"stbl", b"stsd"]:
        data = next(value for id_, value in boxes(data) if id_ == name)
    visual_entry = next(value for id_, value in boxes(data[8:]) if id_ == tag)
    payload = next(value for id_, value in boxes(visual_entry[78:]) if id_ == atom)
    if atom == b"vpcC":
        if len(payload) != 12 or payload[:4] != b"\x01\0\0\0" or payload[10:12] != b"\0\0":
            raise ValueError("Expected a v1 VPCodecConfigurationRecord without initialization data")
    elif len(payload) < 4 or payload[0] != 0x81:
        raise ValueError("Invalid version marker in av1C")
    return payload


def reference(raw, depth):
    unit = 2 if depth == 10 else 1
    luma = WIDTH * HEIGHT * unit
    chroma = luma // 4
    size = luma + 2 * chroma
    if len(raw) != FRAMES * size:
        raise ValueError("Unexpected decoded reference geometry or frame count")
    rows = []
    for index in range(FRAMES):
        frame = raw[index * size:(index + 1) * size]
        rows.append([index + 1, digest(frame[:luma]), digest(frame[luma:luma + chroma]),
                     digest(frame[luma + chroma:])])
    return rows


def normalize_av1_ivf(path):
    # The IVF muxer can reinsert an empty Temporal Delimiter OBU even
    # after the bitstream filter, while MP4 and Matroska remove it.
    source = path.read_bytes()
    output = bytearray(source[:32])
    offset = 32
    for _ in range(FRAMES):
        size, pts = struct.unpack_from("<IQ", source, offset)
        payload = source[offset + 12:offset + 12 + size]
        if len(payload) != size or not payload:
            raise ValueError("Invalid generated AV1 packet")
        if payload.startswith(b"\x12\x00"):
            payload = payload[2:]
        output.extend(struct.pack("<IQ", len(payload), pts))
        output.extend(payload)
        offset += 12 + size
    if offset != len(source):
        raise ValueError("Unexpected AV1 IVF length")
    path.write_bytes(output)


def split_alt_ref_ivf(source, destination, config, key_flags, superframes):
    # Only split the generated P0 fixture after checking both VP9 show bits
    # and the frame lengths. A hidden component keeps its packet's timestamp.
    spans = {row["timestamp"]: row["component_sizes"] for row in superframes}
    header = bytearray(source[:32])
    output = bytearray()
    sync, shown = bytearray(), bytearray()
    offset = 32
    for key in key_flags:
        size, pts = struct.unpack_from("<IQ", source, offset)
        offset += 12
        components = spans.get(pts, [size])
        for index, length in enumerate(components):
            packet = source[offset:offset + length]
            offset += length
            expected_shown = int(index == len(components) - 1)
            if len(components) > 1:
                if packet[0] >> 4 != 8 or packet[0] & 8 or ((packet[0] >> 1) & 1) != expected_shown:
                    raise ValueError("Expected a hidden P0 alt-ref frame followed by a shown frame")
            output.extend(struct.pack("<IQ", length, pts))
            output.extend(packet)
            sync.append(int(bool(key and index == 0)))
            shown.append(expected_shown)
        offset += size - sum(components)
    if offset != len(source):
        raise ValueError("Bad IVF length after split")
    struct.pack_into("<I", header, 24, len(sync))
    destination.write_bytes(header + output)
    destination.with_suffix(".ivf.config").write_bytes(config)
    destination.with_suffix(".ivf.keys").write_bytes(sync)
    destination.with_suffix(".ivf.shown").write_bytes(shown)
    return len(sync)


def generate(out):
    manifest = {}
    for name, (codec, depth, encoder, opts) in CASES.items():
        pixel = "yuv420p10le" if depth == 10 else "yuv420p"
        extension = "mp4" if codec in {"h264", "hevc"} else "ivf"
        primary = out / f"{name}.{extension}"
        encode = [
            "-y", "-f", "lavfi", "-i",
            f"testsrc2=size={WIDTH}x{HEIGHT}:rate={RATE},trim=end_frame={FRAMES},format={pixel}",
            "-threads", "2", "-c:v", encoder, *opts, "-g", str(FRAMES),
            "-color_range", "tv", "-colorspace", "bt709", "-color_primaries", "bt709", "-color_trc", "bt709",
        ]
        if name == "vp9-p0-alt":
            with tempfile.TemporaryDirectory(dir=out) as directory:
                log = str(Path(directory) / "pass")
                ffmpeg(*encode, "-pass", "1", "-passlogfile", log, "-f", "ivf", Path(directory) / "first.ivf")
                ffmpeg(*encode, "-pass", "2", "-passlogfile", log, primary)
        else:
            ffmpeg(*encode, primary)
        if codec == "av1":
            normalize_av1_ivf(primary)
        tags = {"vp9": (b"vp09", b"vpcC"), "av1": (b"av01", b"av1C")}
        inputs = [primary]
        if extension == "ivf":
            containers = ["mkv", "webm"]
            if codec in tags:
                containers.append("mp4")
            for container in containers:
                path = out / f"{name}.{container}"
                ffmpeg("-y", "-i", primary, "-c:v", "copy", path)
                inputs.append(path)
            if codec in tags:
                tag, atom = tags[codec]
                payload_config = config_from_mp4(out / f"{name}.mp4", tag, atom)
                if codec == "vp9" and (payload_config[4], payload_config[6] >> 4) != (0 if depth == 8 else 2, depth):
                    raise ValueError("vpcC profile or bit depth differs from the fixture")
                configured = out / f"{name}-config.ivf"
                configured.write_bytes(primary.read_bytes())
                configured.with_suffix(".ivf.config").write_bytes(payload_config)
                inputs.append(configured)
        baseline = probe(primary)
        stream, = baseline["streams"]
        if (stream["codec_name"], stream["width"], stream["height"], stream["pix_fmt"]) != (
            codec, WIDTH, HEIGHT, pixel
        ):
            raise ValueError(f"Wrong encoded stream: {name}: {stream}")
        packets = baseline["packets"]
        if len(packets) != FRAMES or ["K" in packet["flags"] for packet in packets] != [True] + [False] * (FRAMES - 1):
            raise ValueError(f"Expected one opening keyframe and {FRAMES - 1} non-key packets: {name}")
        key_flags = bytes("K" in packet["flags"] for packet in packets)
        for path in inputs:
            if path.suffix == ".ivf":
                path.with_suffix(".ivf.keys").write_bytes(key_flags)
            hashes = [pkt["data_hash"] for pkt in probe(path)["packets"]]
            if hashes != [pkt["data_hash"] for pkt in packets]:
                raise ValueError(f"Remux changed compressed packets: {path.name}")
        # FFmpeg's software decoder may differ from libaom in some builds.
        decoder = "libdav1d" if codec == "av1" else codec
        raw = ffmpeg("-threads", "2", "-c:v", decoder, "-i", primary, "-pix_fmt", pixel,
                     "-threads", "1", "-f", "rawvideo", "-")
        rows = reference(raw, depth)
        (out / f"{name}.planes").write_text(
            "".join(f"{index} 0:{index - 1}/{RATE} {y} {u} {v}\n" for index, y, u, v in rows)
        )
        manifest[name] = {"codec": codec, "depth": depth, "profile": stream["profile"],
                          "width": WIDTH, "height": HEIGHT, "packets": packets,
                          "reference_decoder": decoder, "inputs": [path.name for path in inputs]}
        if extension == "ivf":
            source = primary.read_bytes()
            start = 32
            superframes = []
            with (out / f"{name}.packets").open("wb") as elementary:
                for packet in packets:
                    size, timestamp = struct.unpack_from("<IQ", source, start)
                    payload = source[start + 12:start + 12 + size]
                    if packet["data_hash"].lower() != f"sha256:{digest(payload)}" or timestamp >= FRAMES:
                        raise ValueError(f"Invalid IVF packet: {name}")
                    if codec == "vp9":
                        marker = payload[-1]
                        count = (marker & 7) + 1
                        width = ((marker >> 3) & 3) + 1
                        trailer = count * width + 2
                        if marker >> 5 == 6 and count > 1 and len(payload) > trailer and payload[-trailer] == marker:
                            sizes = [int.from_bytes(payload[j:j + width], "little")
                                     for j in range(len(payload) - trailer + 1, len(payload) - 1, width)]
                            if all(sizes) and sum(sizes) == len(payload) - trailer:
                                superframes.append({"timestamp": timestamp, "component_sizes": sizes})
                    elementary.write(payload)
                    start += 12 + size
            if start != len(source):
                raise ValueError(f"Trailing IVF data: {name}")
            if codec == "vp9":
                if bool(superframes) != (name == "vp9-p0-alt"):
                    raise ValueError(f"Superframe coverage differs from the intended control: {name}")
                manifest[name]["superframes"] = superframes
                if superframes:
                    split = out / f"{name}-split-config.ivf"
                    count = split_alt_ref_ivf(source, split, payload_config, key_flags, superframes)
                    split_pixels = ffmpeg("-threads", "2", "-c:v", decoder, "-i", split,
                                          "-pix_fmt", pixel, "-threads", "1", "-f", "rawvideo", "-")
                    if split_pixels != raw:
                        raise ValueError("Split and packed streams differ in displayed pixels")
                    manifest[name]["split_control"] = {"file": split.name, "packets": count,
                                                       "displayed_frames": FRAMES}
    (out / "manifest.json").write_text(json.dumps(manifest, indent=2, sort_keys=True) + "\n")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    args.output.mkdir(parents=True, exist_ok=True)
    generate(args.output)
