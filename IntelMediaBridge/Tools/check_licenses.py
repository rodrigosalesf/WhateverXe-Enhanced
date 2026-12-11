#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-3-Clause
"""Mechanical source/notice provenance audit; not a codec patent certification."""
import hashlib
import json
from pathlib import Path
import re

root = Path(__file__).resolve().parents[1]
lock = json.loads((root / "Dependencies/lock.json").read_text())
errors = []
imports = set()


def local(relative):
    path = (root / relative).resolve()
    if not path.is_relative_to(root) or not path.is_file():
        errors.append(f"Missing or nonlocal source/notice: {relative}")
        return None
    return path


def check_hash(relative, expected):
    path = local(relative)
    if path and (not re.fullmatch(r"[0-9a-f]{64}", expected or "") or
                 hashlib.sha256(path.read_bytes()).hexdigest() != expected):
        errors.append(f"Hash differs from the reviewed import/notice: {relative}")


if lock.get("schema_version") != 1:
    errors.append("Unsupported dependency lock schema")
for dependency in lock["dependencies"]:
    if not re.fullmatch(r"[0-9a-f]{40}", dependency.get("commit", "")):
        errors.append(f"Unpinned dependency: {dependency['name']}")
    if not dependency.get("license") or not dependency.get("repository", "").startswith("https://"):
        errors.append(f"Incomplete attribution: {dependency['name']}")
    if dependency["linked"] != (dependency["role"] == "selected-source-import"):
        errors.append(f"Ambiguous linked/reference status: {dependency['name']}")
    if dependency["linked"]:
        if not dependency.get("imports") or not dependency.get("notice_files"):
            errors.append(f"Linked component missing source or notices: {dependency['name']}")
        for item in dependency["imports"]:
            imports.add(item["destination"])
            if not item.get("modifications") or not re.fullmatch(r"[0-9a-f]{64}", item.get("source_sha256", "")):
                errors.append(f"Missing origin/modification record: {item['destination']}")
            check_hash(item["destination"], item.get("destination_sha256"))
        for notice in dependency["notice_files"]:
            if notice not in lock["license_file_sha256"]:
                errors.append(f"Unhashed notice: {notice}")
for name, expected in lock["license_file_sha256"].items():
    check_hash(name, expected)
for name in ("LICENSE", "THIRD_PARTY_NOTICES.md"):
    local(name)
suffixes = {".cpp", ".hpp", ".h", ".m", ".iig", ".py", ".sh", ".xcconfig"}
for directory in ("Sources", "Tests", "Tools", "Packaging"):
    for path in (root / directory).rglob("*"):
        relative = path.relative_to(root).as_posix()
        if path.suffix in suffixes and relative not in imports:
            if "SPDX-License-Identifier:" not in path.read_text()[:2048]:
                errors.append(f"Original source missing license identifier: {relative}")
if errors:
    print(json.dumps({"status": "failed", "errors": errors}, indent=2))
    raise SystemExit(1)
print(json.dumps({"status": "passed", "pinned_references": len(lock["dependencies"]),
                  "compiled_external_imports": len(imports),
                  "hashed_notices": len(lock["license_file_sha256"]),
                  "scope": "source hashes and notices; no patent/distribution certification"}))
