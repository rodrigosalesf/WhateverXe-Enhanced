#!/usr/bin/env python3
"""Validate the observed single-pipeline subset of AIRP before translation."""
import argparse
import json
from pathlib import Path


PIXEL_FORMATS = {"Invalid": 0, "RGBA8Unorm": 70, "Depth16Unorm": 250, "Depth32Float": 252}


class FormatError(ValueError):
    pass


class Reader:
    def __init__(self, data):
        self.data = data

    def span(self, start, length):
        if start < 0 or length < 0 or start + length > len(self.data):
            raise FormatError("reference outside AIRP")
        return self.data[start:start + length]

    def number(self, start, width, signed=False):
        if start % width:
            raise FormatError("unaligned scalar or reference")
        return int.from_bytes(self.span(start, width), "little", signed=signed)

    def follow(self, position):
        distance = self.number(position, 4)
        if distance < 4:
            raise FormatError("invalid forward reference")
        return position + distance

    def string(self, position):
        length = self.number(position, 4)
        raw = self.span(position + 4, length + 1)
        if not length or raw[-1] or b"\0" in raw[:-1]:
            raise FormatError("invalid function string")
        try:
            return raw[:-1].decode("utf-8")
        except UnicodeDecodeError as exc:
            raise FormatError("invalid function string encoding") from exc


class Table:
    def __init__(self, reader, start, fields):
        self.reader = reader
        self.start = start
        vtable = start - reader.number(start, 4, signed=True)
        length = reader.number(vtable, 2)
        self.size = reader.number(vtable + 2, 2)
        if min(vtable, start) < 8 or length < 4 or length % 2 or self.size < 4:
            raise FormatError("invalid table header")
        reader.span(vtable, length)
        reader.span(start, self.size)
        if vtable < start + self.size and start < vtable + length:
            raise FormatError("object and vtable overlap")
        self.offsets = {}
        for slot in range((length - 4) // 2):
            offset = reader.number(vtable + 4 + slot * 2, 2)
            if not offset:
                continue
            if slot not in fields or offset < 4 or offset + fields[slot] > self.size:
                raise FormatError(f"invalid or unrecognized field {slot}")
            self.offsets[slot] = offset
        intervals = sorted((offset, offset + fields[slot]) for slot, offset in self.offsets.items())
        if any(a[1] > b[0] for a, b in zip(intervals, intervals[1:])):
            raise FormatError("table fields overlap")

    def scalar(self, slot, width, default=None):
        offset = self.offsets.get(slot)
        return default if offset is None else self.reader.number(self.start + offset, width)

    def boolean(self, slot, default=False):
        value = self.scalar(slot, 1, int(default))
        if value not in (0, 1):
            raise FormatError("invalid boolean")
        return bool(value)

    def pointer(self, slot, required=True):
        offset = self.offsets.get(slot)
        if offset is not None:
            target = self.reader.follow(self.start + offset)
            if target < self.start + self.size:
                raise FormatError("reference overlaps parent table")
            return target
        if required:
            raise FormatError(f"missing field {slot}")
        return None


def decode(data):
    if data[4:8] != b"AIRP":
        raise FormatError("missing AIRP identifier")
    reader = Reader(data)
    root = Table(reader, reader.follow(0), {0: 4, 1: 1, 2: 1, 3: 4})
    if root.scalar(0, 4) != 0 or root.scalar(1, 1) != 1:
        raise FormatError("unsupported AIRP root profile")
    kind = root.scalar(2, 1)
    if kind == 2:
        pipe = Table(reader, root.pointer(3), {0: 4, 1: 4})
        options = Table(reader, pipe.pointer(1), {0: 1, 5: 1})
        return {
            "stage": "compute", "function": reader.string(pipe.pointer(0)),
            "icb": options.boolean(5), "width_multiple": options.boolean(0),
        }
    if kind != 1:
        raise FormatError("unsupported pipeline kind")
    pipe = Table(reader, root.pointer(3), {0: 4, 1: 4, 2: 4, 3: 4})
    vertex = Table(reader, pipe.pointer(2), {2: 1, 14: 1})
    render = Table(reader, pipe.pointer(3), {1: 1, 2: 1, 4: 4, 9: 4, 10: 2, 13: 1})
    if vertex.boolean(14) != render.boolean(13) or vertex.boolean(2, True) != render.boolean(1, True):
        raise FormatError("render and vertex options disagree")
    attachment_vector = render.pointer(9, required=False)
    formats = []
    if attachment_vector is not None:
        count = reader.number(attachment_vector, 4)
        if count > 8:
            raise FormatError("invalid color attachment count")
        reader.span(attachment_vector + 4, 4 * count)
        for index in range(count):
            pointer = reader.follow(attachment_vector + 4 + 4 * index)
            if pointer < attachment_vector + 4 + 4 * count:
                raise FormatError("color attachment overlaps vector")
            formats.append(Table(reader, pointer, {0: 2}).scalar(0, 2, 0))
    fragment = pipe.pointer(1, required=False)
    return {
        "stage": "render", "vertex": reader.string(pipe.pointer(0)),
        "fragment": None if fragment is None else reader.string(fragment),
        "icb": render.boolean(13), "sample_count": render.scalar(4, 4, 1),
        "color_formats": formats, "depth_format": render.scalar(10, 2, 0),
        "rasterization": render.boolean(1, True), "alpha_to_coverage": render.boolean(2),
    }


def properties(request):
    if set(request) != {"libraries", "pipelines"}:
        raise FormatError("unsupported top-level pipeline fields")
    libraries = request["libraries"]
    if set(libraries) != {"paths"}:
        raise FormatError("unsupported pipeline library fields")
    library, = libraries["paths"]
    if set(library) != {"label", "path"} or library["path"] != "./batch.metallib":
        raise FormatError("request must use the materialized batch library")
    label = library["label"]
    if not isinstance(label, str) or not label or "#" in label:
        raise FormatError("invalid library label")
    alias = f"alias:{label}#"

    def function(name):
        if not isinstance(name, str) or not name.startswith(alias) or not name[len(alias):]:
            raise FormatError("function references a different library")
        return name[len(alias):]

    (kind, descriptors), = request["pipelines"].items()
    descriptor, = descriptors
    common = {"icb": descriptor.get("support_indirect_command_buffers", False)}
    if kind == "compute_pipelines":
        if set(descriptor) - {"compute_function", "support_indirect_command_buffers",
                              "threadgroup_size_is_multiple_of_thread_execution_width"}:
            raise FormatError("unverified compute descriptor field")
        return {
            **common, "stage": "compute", "function": function(descriptor["compute_function"]),
            "width_multiple": descriptor.get("threadgroup_size_is_multiple_of_thread_execution_width", False),
        }
    if kind != "render_pipelines":
        raise FormatError("unsupported pipeline request")
    if set(descriptor) - {"vertex_function", "fragment_function", "support_indirect_command_buffers",
                          "raster_sample_count", "color_attachments", "depth_attachment_pixel_format",
                          "rasterization_enabled", "alpha_to_coverage_enabled"}:
        raise FormatError("unverified render descriptor field")
    attachments = descriptor.get("color_attachments", [])
    if not isinstance(attachments, list) or any(
        not isinstance(attachment, dict) or set(attachment) != {"pixel_format"} for attachment in attachments
    ):
        raise FormatError("unverified color attachment field")
    fragment = descriptor.get("fragment_function")
    return {
        **common, "stage": "render", "vertex": function(descriptor["vertex_function"]),
        "fragment": None if fragment is None else function(fragment),
        "sample_count": descriptor.get("raster_sample_count", 1),
        "color_formats": [PIXEL_FORMATS[a["pixel_format"]] for a in attachments],
        "depth_format": PIXEL_FORMATS[descriptor.get("depth_attachment_pixel_format", "Invalid")],
        "rasterization": descriptor.get("rasterization_enabled", True),
        "alpha_to_coverage": descriptor.get("alpha_to_coverage_enabled", False),
    }


def verify(data, request):
    actual = decode(data)
    try:
        expected = properties(request)
    except FormatError:
        raise
    except (AttributeError, KeyError, TypeError, ValueError) as exc:
        raise FormatError("unsupported or malformed pipeline request") from exc
    if actual.keys() != expected.keys():
        raise FormatError("pipeline stage mismatch")
    differences = [key for key in actual if type(actual[key]) is not type(expected[key]) or actual[key] != expected[key]]
    if differences:
        raise FormatError("descriptor mismatch: " + ", ".join(differences))
    return actual


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("artifact", type=Path)
    parser.add_argument("--descriptor", type=Path)
    parser.add_argument("--compare", type=Path, help="compare two decoded AIRP files by field")
    args = parser.parse_args()
    try:
        blob = args.artifact.read_bytes()
        if args.descriptor:
            result = verify(blob, json.loads(args.descriptor.read_text()))
        else:
            result = decode(blob)
        if args.compare:
            other = decode(args.compare.read_bytes())
            result = {
                "before": result, "after": other,
                "changed": sorted(key for key in result.keys() | other.keys() if result.get(key) != other.get(key)),
            }
    except (FormatError, OSError, json.JSONDecodeError) as exc:
        parser.exit(1, f"{exc}\n")
    print(json.dumps(result, sort_keys=True))


if __name__ == "__main__":
    main()
