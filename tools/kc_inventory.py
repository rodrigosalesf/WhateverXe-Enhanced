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
FIXUP_HEADER = struct.Struct("<7I")
START_SEGMENT = struct.Struct("<IHHQIH")
KERNEL_CHAIN_STRIDE = {8: 4, 11: 1}
START_NONE = 0xFFFF
START_OVERFLOW = 0x8000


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
        name = queries.get(bytes(data[begin:end]))
        if name is not None:
            matches[name].append({"type": kind, "section": section,
                                  "description": desc, "value": value})
    return matches


def map_symbol_offsets(record):
    sections = [section for segment in record["segments"] for section in segment["sections"]]
    for matches in record["symbols"].values():
        for match in matches:
            ordinal = match["section"]
            if (match["type"] & 0x0E) != 0x0E or not 1 <= ordinal <= len(sections):
                continue
            section = sections[ordinal - 1]
            delta = match["value"] - section["address"]
            if section["offset"] is not None and 0 <= delta < section["size"]:
                match["file_offset"] = section["offset"] + delta
                match["section_name"] = section["name"]


def page_heads(table, offset, total, pages, page):
    head, = struct.unpack_from("<H", table, offset + page * 2)
    if head == START_NONE:
        return
    if not head & START_OVERFLOW:
        yield head
        return
    index = head & ~START_OVERFLOW
    require(pages <= index < total, "invalid fixup overflow index")
    while index < total:
        value, = struct.unpack_from("<H", table, offset + index * 2)
        yield value & ~START_OVERFLOW
        if value & START_OVERFLOW:
            return
        index += 1
    raise ValueError("unterminated fixup overflow list")


def read_chains(data, record, collection_base, cache_level, selected_offsets=None):
    """Walk the data slots in kernel-cache format 8 or x86_64 format 11."""
    region = record["fixups"]
    begin = region["offset"]
    end = begin + region["size"]
    check_range(begin, FIXUP_HEADER.size, 0, end, "fixup header")
    version, starts, _, _, imports_count, _, _ = FIXUP_HEADER.unpack_from(data, begin)
    require(version == 0 and imports_count == 0 and starts >= FIXUP_HEADER.size,
            "unsupported kernel fixup header")
    start = begin + starts
    check_range(start, 4, begin, end, "fixup starts")
    count, = struct.unpack_from("<I", data, start)
    require(count == len(record["segments"]), "fixup segment count mismatch")
    check_range(start + 4, count * 4, start, end, "fixup segment table")
    offsets = [value for (value,) in struct.iter_unpack("<I", data[start + 4:start + 4 + count * 4])]
    pointers = []
    formats = set()
    for segment, relative in zip(record["segments"], offsets):
        if not relative:
            continue
        if selected_offsets is not None and not any(
            segment["offset"] <= pos < segment["offset"] + segment["size"] for pos in selected_offsets
        ):
            continue
        info = start + relative
        table_floor = start + 4 + count * 4
        check_range(info, START_SEGMENT.size, table_floor, end, "fixup segment header")
        length, page_size, fmt, segment_offset, _, pages = START_SEGMENT.unpack_from(data, info)
        require(fmt in KERNEL_CHAIN_STRIDE and page_size in (4096, 16384),
                "unsupported kernel chain format or page size")
        require(segment_offset == ((segment["address"] - record["address"]) & ((1 << 64) - 1)),
                "fixup segment address mismatch")
        formats.add(fmt)
        table = info + START_SEGMENT.size
        check_range(info, length, table_floor, end, "fixup segment starts")
        total = (length - START_SEGMENT.size) // 2
        require(total >= pages and (length - START_SEGMENT.size) % 2 == 0,
                "invalid fixup page table")
        stride = KERNEL_CHAIN_STRIDE[fmt]
        for page in range(pages):
            page_start = segment["offset"] + page * page_size
            page_end = min(page_start + page_size, segment["offset"] + segment["size"])
            if selected_offsets is not None and not any(page_start <= pos < page_end for pos in selected_offsets):
                continue
            visited = set()
            for head in page_heads(data, table, total, pages, page):
                pos = page_start + head
                while True:
                    check_range(pos, 8, page_start, page_end, "fixup pointer")
                    require(not any(slot in visited for slot in range(pos, pos + 8)),
                            "overlapping fixup pointers")
                    visited.update(range(pos, pos + 8))
                    raw, = struct.unpack_from("<Q", data, pos)
                    level = (raw >> 30) & 3
                    target = raw & ((1 << 30) - 1)
                    next_delta = ((raw >> 51) & 0xFFF) * stride
                    if selected_offsets is None or pos in selected_offsets:
                        pointers.append({
                            "file_offset": pos,
                            "address": segment["address"] + pos - segment["offset"],
                            "target_cache_level": level,
                            "target_offset": target,
                            "target_address": collection_base + target if level == cache_level else None,
                            "authenticated": bool(raw >> 63),
                        })
                    if not next_delta:
                        break
                    pos += next_delta
    return {"formats": sorted(formats), "pointers": pointers}


def attach_vtables(data, record, pointers, slots):
    table = record.get("symtab")
    if table is None:
        return
    end = table["offset"] + table["count"] * NLIST.size
    definitions = {}
    for _, kind, section, _, address in NLIST.iter_unpack(memoryview(data)[table["offset"]:end]):
        if (kind & 0xEE) == 0x0E and section:
            definitions.setdefault(section, []).append(address)
    sections = [section for seg in record["segments"] for section in seg["sections"]]
    for symbol, matches in record.get("symbols", {}).items():
        if not symbol.startswith("__ZTV"):
            continue
        for match in matches:
            if "file_offset" not in match:
                continue
            sec = sections[match["section"] - 1]
            start = match["file_offset"]
            value = match["value"]
            # A nearby definition can be another vtable or ordinary data.
            # Only report this symbol's bounded prefix.
            next_value = min((addr for addr in definitions[match["section"]] if addr > value),
                             default=sec["address"] + sec["size"])
            stop = min(sec["offset"] + sec["size"], start + next_value - value)
            match["vtable_slots"] = {
                slot: pointers[start + slot * 8] for slot in range(slots)
                if start + (slot + 1) * 8 <= stop and start + slot * 8 in pointers
            }


def inspect(data, identifiers=(), symbols=(), cache_level=None, vtable_slots=0):
    """Return metadata only. Fileset member offsets are collection-relative."""
    cpu, subtype, kind, end, root = commands(data, 0)
    require(kind == 12, "expected MH_FILESET")
    require(cache_level is None or 0 <= cache_level <= 3, "invalid kernel cache level")
    require(0 <= vtable_slots <= 128 and (not vtable_slots or cache_level is not None),
            "vtable slots require a kernel cache level and a count of 1 to 128")
    root_text = [SEGMENT.unpack_from(data, pos)[3]
                 for opcode, pos, length in root
                 if opcode == 0x19 and length >= SEGMENT.size and
                 SEGMENT.unpack_from(data, pos)[2].rstrip(b"\0") == b"__TEXT"]
    collection_base = root_text[0] if root_text else 0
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
            map_symbol_offsets(record)
        if cache_level is not None and "fixups" in record:
            record["fixup_chains"] = read_chains(data, record, collection_base, cache_level)
        records.append(record)

    if vtable_slots:
        starts = {
            match["file_offset"] + i * 8
            for record in records
            for name, matches in record.get("symbols", {}).items() if name.startswith("__ZTV")
            for match in matches if "file_offset" in match
            for i in range(vtable_slots)
        }
        root_pointers = {}
        root_fixups = [(pos, length) for opcode, pos, length in root if opcode == 0x80000034]
        if starts and root_fixups:
            require(len(root_fixups) == 1 and root_fixups[0][1] == LINKEDIT_DATA.size,
                    "invalid root LC_DYLD_CHAINED_FIXUPS")
            _, _, pos, size = LINKEDIT_DATA.unpack_from(data, root_fixups[0][0])
            check_range(pos, size, 0, len(data), "root chained fixups")
            root_record = {
                "segments": [segment(data, pos, length) for opcode, pos, length in root if opcode == 0x19],
                "address": collection_base,
                "fixups": {"offset": pos, "size": size},
            }
            chains = read_chains(data, root_record, collection_base, cache_level, starts)
            root_pointers = {pointer["file_offset"]: pointer for pointer in chains["pointers"]}
        for record in records:
            pointers = dict(root_pointers)
            member = record.get("fixup_chains")
            if member is not None:
                member_pointers = member.pop("pointers")
                member["count"] = len(member_pointers)
                for pointer in member_pointers:
                    file_offset = pointer["file_offset"]
                    require(file_offset not in pointers or pointers[file_offset] == pointer,
                            "conflicting root and member fixups")
                    pointers[file_offset] = pointer
            attach_vtables(data, record, pointers, vtable_slots)
    return {"cpu_type": cpu, "cpu_subtype": subtype, "member_count": len(members), "entries": records}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("collection", type=Path)
    parser.add_argument("--entry", action="append", default=[], help="exact fileset bundle identifier (repeatable)")
    parser.add_argument("--symbol", action="append", default=[], help="exact nlist spelling (repeatable)")
    parser.add_argument("--cache-level", type=int, choices=range(4),
                        help="decode member chains using this collection's explicit cache level")
    parser.add_argument("--vtable-slots", type=int, default=0,
                        help="report fixups only for up to this many physical slots of named vtables")
    args = parser.parse_args()
    try:
        with args.collection.open("rb") as source, mmap.mmap(source.fileno(), 0, access=mmap.ACCESS_READ) as data:
            result = inspect(data, args.entry, args.symbol, args.cache_level, args.vtable_slots)
            result["collection_sha256"] = hashlib.sha256(data).hexdigest()
    except (OSError, ValueError) as error:
        parser.exit(1, f"{parser.prog}: {error}\n")
    print(json.dumps(result, indent=2))


if __name__ == "__main__":
    main()
