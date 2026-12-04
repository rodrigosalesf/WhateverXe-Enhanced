#!/usr/bin/env python3
"""Read-only attribution of registry counter locations, not allocation ownership."""
import json
import plistlib
import sys
from collections import Counter

from gpu_memory_probe import COUNTER_KEYS, uint

MAX_NODES = 100000
MAX_OBSERVATIONS = 8192


def analyze(roots):
    if not isinstance(roots, list) or len(roots) > MAX_NODES:
        raise ValueError("invalid registry roots")
    stack = list(reversed(roots))
    observations = []
    identities = Counter()
    seen = 0
    while stack:
        node = stack.pop()
        seen += 1
        if seen > MAX_NODES or not isinstance(node, dict):
            raise ValueError("invalid registry tree")
        raw_id = node.get("IORegistryEntryID")
        identity = str(raw_id) if uint(raw_id, positive=True) else None
        if identity is not None:
            identities[identity] += 1
        locations = [("direct", node)]
        if "PerformanceStatistics" in node:
            locations.append(("PerformanceStatistics", node["PerformanceStatistics"]))
        for location, properties in locations:
            counters = {}
            valid = isinstance(properties, dict)
            if valid:
                for key in COUNTER_KEYS:
                    if key not in properties:
                        continue
                    value = properties[key]
                    counters[key] = ({"status": "high-bit-set" if value >= 1 << 63
                                      else "unsigned-observed", "raw_decimal": str(value)}
                                     if uint(value) else {"status": "invalid"})
            if counters or not valid:
                if len(observations) >= MAX_OBSERVATIONS:
                    raise ValueError("too many registry observations")
                observations.append({"entry_id": identity, "location": location,
                                     "status": "observed" if valid else "invalid",
                                     "counters": counters})
        children = node.get("IORegistryEntryChildren", [])
        if not isinstance(children, list) or len(children) + len(stack) + seen > MAX_NODES:
            raise ValueError("invalid registry children")
        stack.extend(reversed(children))
    for row in observations:
        row["repeated_entry_id"] = identities[row["entry_id"]] > 1
    return {"schema": "wex-memory-provenance-v1", "observations": observations,
            "limitations": ["Entry IDs identify registry services only within the same boot.",
                            "Locations and repeated entries are never summed or merged.",
                            "No atomicity, allocation ownership, residency or leak verdict."]}


def main():
    import plist_safe

    try:
        raw = sys.stdin.buffer.read(plist_safe.MAX_BYTES + 1)
        report = analyze(plist_safe.loads(raw))
    except (ValueError, plistlib.InvalidFileException, OSError):
        print("Invalid or oversized registry plist", file=sys.stderr)
        return 2
    print(json.dumps(report, indent=2, allow_nan=False))
    return 0


if __name__ == "__main__":
    sys.exit(main())
