#!/usr/bin/env python3
"""Inspect observed Intel patch-token v1062 outputs. Never load them as code."""
import argparse
from dataclasses import dataclass
import hashlib
import json
import plistlib
from pathlib import Path
import struct

PROGRAM = struct.Struct("<4s6I")
KERNEL = struct.Struct("<IQ7I")
MACH_HEADER = struct.Struct("<IiiIIIII")
SECTION = struct.Struct("<16s16sQQ8I")
LIMIT = 16 * 1024 * 1024


class FormatError(ValueError):
    pass


def span(blob, start, size):
    if start < 0 or size < 0 or start + size > len(blob):
        raise FormatError("truncated Intel output")
    return blob[start:start + size]


@dataclass
class Cursor:
    blob: bytes
    offset: int = 0

    def take(self, size):
        value = span(self.blob, self.offset, size)
        self.offset += size
        return value


@dataclass
class Kernel:
    name: str
    isa: bytes
    heap_size: int
    general: bytes
    dynamic: bytes
    surface: bytes
    patch: bytes


def parse(blob):
    cursor = Cursor(blob)
    magic, version, device, pointer, count, stepping, patches = PROGRAM.unpack(cursor.take(PROGRAM.size))
    if magic != b"CTNI" or version != 1062 or pointer != 8 or not 1 <= count <= 64:
        raise FormatError("unsupported Intel program header")
    program_patch = cursor.take(patches)
    kernels = []
    for _ in range(count):
        _, _, name_size, patch, heap, general, dynamic, surface, unpadded = KERNEL.unpack(cursor.take(KERNEL.size))
        if not 1 <= name_size <= 4096 or not 0 < unpadded <= heap:
            raise FormatError("invalid Intel kernel lengths")
        raw_name, terminator, padding = cursor.take(name_size).partition(b"\0")
        if not raw_name or not terminator or any(padding):
            raise FormatError("invalid Intel kernel name")
        try:
            name = raw_name.decode("utf-8")
        except UnicodeDecodeError as exc:
            raise FormatError("invalid Intel kernel name encoding") from exc
        isa = cursor.take(heap)[:unpadded]
        kernels.append(Kernel(name, isa, heap, cursor.take(general), cursor.take(dynamic),
                              cursor.take(surface), cursor.take(patch)))
    if cursor.offset != len(blob):
        raise FormatError("unexpected bytes after the Intel patch-token payload")
    return {"version": version, "device": device, "stepping": stepping,
            "program_patch_bytes": len(program_patch)}, kernels


def compute_section(blob):
    header = MACH_HEADER.unpack(span(blob, 0, MACH_HEADER.size))
    magic, cpu, _, _, count, size, _, _ = header
    commands_end = MACH_HEADER.size + size
    if magic != 0xfeedfacf or cpu != 0x01000015 or count > size // 8 or commands_end > len(blob):
        raise FormatError("expected a 64-bit Intel GPU Mach-O")
    position = MACH_HEADER.size
    result = None
    for _ in range(count):
        command, length = struct.unpack("<II", span(blob, position, 8))
        if length < 8 or length % 8 or position + length > commands_end:
            raise FormatError("invalid Mach-O load command")
        if command == 0x19:
            if length < 72:
                raise FormatError("invalid Mach-O segment")
            segname = span(blob, position + 8, 16).rstrip(b"\0")
            file_offset, file_size = struct.unpack_from("<QQ", blob, position + 40)
            sections = struct.unpack_from("<I", blob, position + 64)[0]
            if 72 + sections * SECTION.size != length:
                raise FormatError("invalid Mach-O section count")
            for index in range(sections):
                fields = SECTION.unpack_from(blob, position + 72 + index * SECTION.size)
                name, segment, _, section_size, offset = fields[:5]
                if (segment.rstrip(b"\0"), name.rstrip(b"\0")) == (b"__TEXT", b"__compute"):
                    if segname != b"__TEXT" or offset < file_offset or offset + section_size > file_offset + file_size:
                        raise FormatError("compute section outside its owning segment")
                    if result is not None or offset < commands_end:
                        raise FormatError("invalid or repeated compute section")
                    result = span(blob, offset, section_size)
        position += length
    if result is None or position != commands_end:
        raise FormatError("missing compute section or inconsistent Mach-O commands")
    return result


def metal(blob):
    section = compute_section(blob)
    profile, count, pointer, end = struct.unpack("<4I", span(section, 0, 16))
    if profile != 1 or pointer != 16 or end < 20 or end > len(section) or ((end + 15) & ~15) != len(section):
        raise FormatError("unsupported Metal compute envelope")
    displacement, = struct.unpack("<I", span(section, pointer, 4))
    start = pointer + displacement
    header, kernels = parse(span(section, start, end - start))
    if count != len(kernels):
        raise FormatError("Metal and Intel disagree on kernel count")
    return {**header, "outer_trailer": measure(section[end:])}, kernels


def opencl(blob):
    if blob[:8] != b"WEXCLB01" or len(blob) < 80:
        raise FormatError("expected WEXCL archive")
    length, = struct.unpack_from("<Q", blob, 72)
    payload = blob[80:]
    if length != len(payload) or hashlib.sha256(payload).digest() != blob[40:72]:
        raise FormatError("invalid WEXCL archive payload")
    try:
        container = plistlib.loads(payload)
        raw = container["clBinaryData"]
        if not isinstance(raw, bytes):
            raise FormatError("invalid OpenCL binary data")
    except (TypeError, KeyError, plistlib.InvalidFileException, ValueError) as exc:
        raise FormatError("unsupported Apple OpenCL envelope") from exc
    if len(raw) < 25:
        raise FormatError("truncated Apple OpenCL envelope")
    _, version, total, _, count, record = struct.unpack_from("<6I", raw)
    if version != 10000 or total != len(raw) or count != 1 or raw[24] != 0:
        raise FormatError("unsupported Apple OpenCL binary profile")
    return parse(span(raw, 25, record - 1))


def measure(data):
    return {"bytes": len(data), "sha256": hashlib.sha256(data).hexdigest()}


def patch_records(blob):
    """Read the CTNI v1062 record envelope without interpreting token payloads."""
    cursor = Cursor(blob)
    end = len(blob)
    while cursor.offset < end:
        offset = cursor.offset
        tag, size = struct.unpack("<II", cursor.take(8))
        if size < 8:
            raise FormatError("invalid patch-token record length")
        yield offset, tag, cursor.take(size - 8)


def compare_patch_records(before, after):
    baseline = list(patch_records(before))
    candidate = list(patch_records(after))
    baseline_shape = [(tag, len(payload) + 8) for _, tag, payload in baseline]
    candidate_shape = [(tag, len(payload) + 8) for _, tag, payload in candidate]
    if baseline_shape != candidate_shape:
        return {"same_layout": False, "before": baseline_shape, "after": candidate_shape}
    changes = []
    for (offset, tag, left), (_, _, right) in zip(baseline, candidate):
        if left != right:
            changes.append({
                "record_offset": offset,
                "tag": tag,
                "record_bytes": len(left) + 8,
                "payload_offsets": [index for index, (a, b) in enumerate(zip(left, right)) if a != b],
            })
    return {"same_layout": True, "record_count": len(baseline), "changes": changes}


def read_artifact(path, decode):
    with path.open("rb") as stream:
        blob = stream.read(LIMIT + 1)
    if len(blob) > LIMIT:
        raise FormatError("artifact exceeds size limit")
    return decode(blob)


def compare_kernels(header, kernels, other_header, other_kernels):
    identity = ("version", "device", "stepping")
    if any(header[key] != other_header[key] for key in identity):
        raise FormatError("different Intel executable targets")
    if [k.name for k in kernels] != [k.name for k in other_kernels]:
        raise FormatError("different kernel names or order")
    return [
        {"index": index, "name": left.name, "isa_bytes": [len(left.isa), len(right.isa)],
         "equal_surface": left.surface == right.surface,
         "patch": compare_patch_records(left.patch, right.patch)}
        for index, (left, right) in enumerate(zip(kernels, other_kernels))
    ]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("artifact", type=Path)
    parser.add_argument("--format", choices=("metal", "opencl"), required=True)
    parser.add_argument("--isa-dir", type=Path, help="new directory for offline ISA extraction")
    parser.add_argument("--compare", type=Path, help="compare CTNI kernel patch records offline")
    args = parser.parse_args()
    try:
        decode = metal if args.format == "metal" else opencl
        header, kernels = read_artifact(args.artifact, decode)
        if args.compare:
            other_header, other_kernels = read_artifact(args.compare, decode)
            header["comparison"] = compare_kernels(header, kernels, other_header, other_kernels)
        if args.isa_dir:
            args.isa_dir.mkdir()
            for index, kernel in enumerate(kernels):
                (args.isa_dir / f"kernel-{index}.isa").write_bytes(kernel.isa)
    except (FormatError, OSError) as exc:
        parser.exit(1, f"{exc}\n")
    header["kernels"] = [
        {"name": k.name, "isa": measure(k.isa), "heap_bytes": k.heap_size,
         "general": measure(k.general), "dynamic": measure(k.dynamic), "surface": measure(k.surface),
         "patch": measure(k.patch)} for k in kernels
    ]
    print(json.dumps(header, indent=2))


if __name__ == "__main__":
    main()
