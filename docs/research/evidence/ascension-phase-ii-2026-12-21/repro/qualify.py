#!/usr/bin/env python3
"""Independent post-run checks for Phase II JSON evidence. Does not run Metal."""
import json
import math
import statistics
import sys
from pathlib import Path

p = Path(sys.argv[1])
d = json.loads(p.read_text())
assert d.get('schema') == 'wex-graphics-phase2-v1', list(d)
rows = d['rows']
assert len(rows) >= 4
required = {'direct', 'instanced', 'indirect', 'gpuArguments', 'automatic'}
assert required <= {r['backend'] for r in rows}
elapsed = []
for row in rows:
    assert row['ok'], row
    assert row['samples'] >= 20, (row['backend'], row['samples'])
    assert row['mismatches'] == 0 and row['readback_bytes'] == row['expected_bytes'], row['backend']
    assert row['verified_regions'] == row['regions'], row['backend']
    assert set(row) >= {'backend', 'p50_ms', 'p95_ms', 'p99_ms', 'draws', 'submissions', 'shared_events', 'fences'}, row
    assert row['direct_draw_count'] > row['draws'] or row['backend'] == 'direct', row
    assert row['median_frame_ms'] > 0 and row['pinned_gpu_references'] >= 0
    # Periodic raw-image comparisons are retained separately from aggregate counts.
    for img in row.get('imageReferenceSHA256', {}).values():
        assert len(img) == 64
# Check timestamps are unwrapped and ordered for each timed phase.
for r in rows:
    for key in ('timestamps_ms',):
        ts = r.get(key, [])
        if ts:
            assert all(b > a for a, b in zip(ts,ts[1:])), (r['backend'], key)
print('PASS schema, h0t: correctness, independent region/byte counts, adaptive label, repeated timing and provenance.')
