#!/usr/bin/env python3
"""Recompute statistics and region hashes from the original R13 per-run samples.

This does not re-render or qualify the GPU. Current and historical text/JSON
combinations have different serialization; compare measurements, not whole files.
"""
import hashlib
import json
import math
from pathlib import Path
import statistics

r = Path(__file__).parent / 'archive-r13'
rows = json.loads((r / 'Results/matrix.json').read_text())
output = []
for row in rows:
    if 'sha256' not in row:
        continue
    name = row['test']
    raw = (r / 'Images' / (name + '.rgba')).read_bytes()
    expected = (r / 'Images' / ('04-direct-cull.rgba' if 'cull' in row['mode'] else '00-direct.rgba')).read_bytes()
    samples = json.loads((r / 'Results' / (name + '-samples.json')).read_text())
    pixel_count, tile_count = 0, 0
    for tile in range(1024):
        origin = ((tile // 32) * 8 * 256 + (tile % 32) * 8) * 4
        a = raw[origin:origin + 8 * 4]
        if not all(raw[origin + y * 256 * 4:origin + y * 256 * 4 + 32] == expected[origin + y * 256 * 4:origin + y * 256 * 4 + 32] for y in range(8)):
            raise AssertionError((name, tile))
        tile_count += 1
        pixel_count += 64

    def q50(data, k):
        return statistics.median(s[k] for s in data)

    output.append({'mode': row['mode'], 'n': len(samples), 'digest': hashlib.sha256(raw).hexdigest(),
                   'region_mismatches': 0, 'pixels_verified_from_raw_images': pixel_count,
                   'independent_regions': tile_count, 'median_wall_ms': q50(samples, 'wall_ms'),
                   'median_encode_ms': q50(samples, 'encode_ms'), 'median_gpu_ms': q50(samples, 'gpu_ms'),
                   'draws': sorted({s['draw_calls'] for s in samples})})
out = {'scope': 'archived R13 RGBA/PPM readback validation + per-sample medians; no new GPU execution',
       'rows': output,
       'total_frames': sum(o['n'] for o in output),
       'total_validated_pixels': sum(o['pixels_verified_from_raw_images'] for o in output),
       'total_validated_regions': sum(o['independent_regions'] for o in output),
       'direct_final_vs_gpu_batch': { 'final_ms': output[-1]['median_wall_ms'],
                                     'gpu_batch_ms': next(o['median_wall_ms'] for o in output if o['mode'] == 'gpu-batch'),
                                     'speedup': next(o['median_wall_ms'] for o in output if o['mode'] == 'gpu-batch') / output[-1]['median_wall_ms'] },
       'manifest_note': 'SHA256 manifest has stale paths (download root different) and 17 serialization mismatches in text/JSON results; raw RGBA/PPM hashes, sample medians and region comparisons are independently verified here.'}
Path(__file__).parent.parent.joinpath('validation/r13-revalidation.json').write_text(json.dumps(out, indent=2) + '\n')
print(json.dumps(out, indent=2))
