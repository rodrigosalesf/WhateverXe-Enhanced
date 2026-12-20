#!/usr/bin/env python3
"""Inventory thin little-endian 64-bit Mach-O kernel collections in place."""

import argparse
import hashlib
import json
import mmap
import struct
from pathlib import Path

HEADER = struct.Struct("<8I")
COMMAND = struct.Struct("<2I")
ENTRY = struct.Struct("<2I2Q2I")
SEGMENT = struct.Struct("<2I16s4Q4I")
SECTION = struct.Struct("<16s16s2Q8I")
SYMTAB = struct.Struct("<6I")
NLIST = struct.Struct("<IBBHQ")
LINKEDIT_DATA = struct.Struct("<4I")
ZERO_FILL = {1, 0xC, 0x12}


def require(condition, message):
    if not condition:
        raise ValueError(message)


def check_range(start, size, lower, upper, name):
    require(lower <= start <= upper and size <= upper - start,
            f"{name} outside file range")


def commands(data, offset):
    check_range(offset, HEADER.size, 0, len(data), "Mach-O header")
    magic, cpu, subtype, kind, count, size, _, _ = HEADER.unpack_from(data, offset)
    require(magic == 0xFEEDFACF, "expected thin little-endian Mach-O 64")
    start = offset + HEADER.size
    check_range(start, size, 0, len(data), "load commands")
    end = start + size
    require(count <= size // COMMAND.size, "invalid load command count")
    entries = []
    for _ in range(count):
        check_range(start, COMMAND.size, 0, end, "load command header")
        opcode, length = COMMAND.unpack_from(data, start)
        require(length >= COMMAND.size and length % 8 == 0, "invalid load command size")
        check_range(start, length, 0, end, "load command")
        entries.append((opcode, start, length))
        start += length
    require(start == end, "load commands do not consume declared size")
    return cpu, subtype, kind, end, entries


def segment(data, offset, length):
    require(length >= SEGMENT.size, "short LC_SEGMENT_64")
    _, _, raw_name, address, vm_size, file_offset, file_size, _, prot, count, _ = (
        SEGMENT.unpack_from(data, offset)
    )
    name = raw_name.rstrip(b"\0").decode("ascii")
    require(length == SEGMENT.size + SECTION.size * count, "invalid section count")
    check_range(file_offset, file_size, 0, len(data), name)
    sections = []
    for index in range(count):
        start = offset + SEGMENT.size + SECTION.size * index
        raw_section, owner, va, size, pos, _, reloc, nreloc, flags, *_ = SECTION.unpack_from(data, start)
        section = raw_section.rstrip(b"\0").decode("ascii")
        require(owner == raw_name, f"{section} segment mismatch")
        check_range(va, size, address, address + vm_size, section)
        file_backed = (flags & 0xFF) not in ZERO_FILL
        if file_backed and size:
            check_range(pos, size, file_offset, file_offset + file_size, section)
        if nreloc:
            check_range(reloc, nreloc * 8, 0, len(data), "section relocations")
        record = {"name": section, "address": va, "offset": pos if file_backed else None,
                  "size": size, "flags": flags, "relocations": nreloc}
        if file_backed and size and section == "__text":
            record["sha256"] = hashlib.sha256(memoryview(data)[pos:pos + size]).hexdigest()
        sections.append(record)
    return {"name": name, "address": address, "offset": file_offset, "size": file_size,
            "initial_protection": prot, "sections": sections}


def lookup_symbols(data, table, names):
    matches = {name: [] for name in sorted(set(names))}
    queries = {name.encode("ascii"): name for name in matches}
    if table is None:
        return matches
    strings = table["strings_offset"]
    strings_end = strings + table["strings_size"]
    for index in range(table["count"]):
        pos = table["offset"] + index * NLIST.size
        strx, kind, section, desc, value = NLIST.unpack_from(data, pos)
        if strx == 0 or kind & 0xE0:  # Empty name or STABS debugging entry.
            continue
        begin = strings + strx
        require(begin < strings_end, "symbol name outside string table")
        end = data.find(b"\0", begin, strings_end)
        require(end >= 0, "unterminated symbol name")
        name = queries.get(data[begin:end])
        if name is not None:
            matches[name].append({"type": kind, "section": section,
                                  "description": desc, "value": value})
    return matches


def inspect(data, identifiers=(), symbols=()):
    """Return metadata only. Fileset member offsets are collection-relative."""
    cpu, subtype, kind, end, root = commands(data, 0)
    require(kind == 12, "expected MH_FILESET")
    wanted = set(identifiers)
    members = {}
    offsets = set()
    for opcode, offset, length in root:
        if opcode != 0x80000035:
            continue
        require(length >= ENTRY.size, "short LC_FILESET_ENTRY")
        _, _, va, child, name_offset, _ = ENTRY.unpack_from(data, offset)
        require(ENTRY.size <= name_offset < length, "invalid fileset identifier offset")
        name, nul, _ = data[offset + name_offset:offset + length].partition(b"\0")
        require(name and nul, "invalid fileset identifier")
        name = name.decode("ascii")
        require(name not in members and child not in offsets, "duplicate fileset member")
        check_range(child, HEADER.size, end, len(data), name)
        members[name] = (va, child)
        offsets.add(child)
    require(wanted <= members.keys(), f"missing fileset entries: {', '.join(sorted(wanted - members.keys()))}")

    records = []
    for name, (va, child) in members.items():
        if wanted and name not in wanted:
            continue
        member_cpu, member_subtype, member_kind, _, member = commands(data, child)
        require(member_cpu == cpu, f"{name} architecture mismatch")
        record = {"identifier": name, "address": va, "offset": child,
                  "cpu_subtype": member_subtype, "filetype": member_kind, "segments": []}
        for opcode, offset, length in member:
            if opcode == 0x19:
                record["segments"].append(segment(data, offset, length))
            elif opcode == 2:
                require(length == SYMTAB.size and "symtab" not in record, "invalid LC_SYMTAB")
                _, _, symoff, nsyms, stroff, strsize = SYMTAB.unpack_from(data, offset)
                check_range(symoff, nsyms * NLIST.size, 0, len(data), "symbol table")
                check_range(stroff, strsize, 0, len(data), "string table")
                record["symtab"] = {"offset": symoff, "count": nsyms,
                                    "strings_offset": stroff, "strings_size": strsize}
            elif opcode == 0x80000034:
                require(length == LINKEDIT_DATA.size and "fixups" not in record,
                        "invalid LC_DYLD_CHAINED_FIXUPS")
                _, _, pos, size = LINKEDIT_DATA.unpack_from(data, offset)
                check_range(pos, size, 0, len(data), "chained fixups")
                record["fixups"] = {"offset": pos, "size": size}
        if symbols:
            record["symbols"] = lookup_symbols(data, record.get("symtab"), symbols)
        records.append(record)
    return {"cpu_type": cpu, "cpu_subtype": subtype, "member_count": len(members), "entries": records}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("collection", type=Path)
    parser.add_argument("--entry", action="append", default=[], help="exact fileset bundle identifier (repeatable)")
    parser.add_argument("--symbol", action="append", default=[], help="exact nlist spelling (repeatable)")
    args = parser.parse_args()
    try:
        with args.collection.open("rb") as source, mmap.mmap(source.fileno(), 0, access=mmap.ACCESS_READ) as data:
            result = inspect(data, args.entry, args.symbol)
            result["collection_sha256"] = hashlib.sha256(data).hexdigest()
    except (OSError, ValueError) as error:
        parser.exit(1, f"{parser.prog}: {error}\n")
    print(json.dumps(result, indent=2))


if __name__ == "__main__":
    main()
