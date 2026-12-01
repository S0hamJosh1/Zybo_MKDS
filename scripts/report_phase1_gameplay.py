#!/usr/bin/env python3
"""Export compact, asset-free evidence from the private gameplay regression logs."""
import json
import hashlib
from pathlib import Path
import re
from check_gameplay_log import check

ROOT = Path(__file__).resolve().parents[1]
results = {}
for name, frames, marker in [('finish', 18000, 'last-finish-run.txt'),
                              ('items', 10000, 'last-items-run.txt'),
                              ('cup_sampled', 60000, 'last-cup-run.txt')]:
    directory = Path((ROOT/'build'/marker).read_text().strip())
    log = (directory/'run.log').read_text()
    if name == 'finish': check(log, frames, finish=True, second_course=True)
    if name == 'items': check(log, frames, fixtures=True)
    summary = re.search(r'RasterIX summary: rendered=(\d+) geometry=(\d+) clears=(\d+) driving=(\d+) fallback=(\d+)', log)
    assert summary and int(summary[5]) == 0 and f'done after {frames} frames' in log
    finished = sorted(set(int(x) for x in re.findall(
        r'PROBE race run=\d+ course=(\d+) frame=\d+ lap=4 checkpoint=-?\d+ status=1 finish_ms=[1-9]\d*', log)))
    if name == 'cup_sampled': assert {18, 20, 22, 31}.issubset(finished), 'Mushroom Cup courses incomplete'
    effects = re.search(r'RasterIX effects: toon_frames=(\d+) fog_frames=(\d+)', log)
    results[name] = {
        'simulation_frames': frames, 'coverage': 'sampled plus display capture' if name == 'cup_sampled' else 'every snapshot',
        'renderer': 'RasterIX software model under ARM QEMU; no FPGA',
        'executable_sha256': (directory/'executable.sha256').read_text().split()[0],
        'private_log_sha256': hashlib.sha256((directory/'run.log').read_bytes()).hexdigest(),
        **dict(zip(('rendered', 'geometry', 'clears', 'driving', 'fallback'), map(int, summary.groups()))),
        'toon_frames': int(effects[1]), 'fog_frames': int(effects[2]),
        'completed_course_ids': finished,
        'item_use_kinds_all_karts': sorted(set(map(int, re.findall(r'PROBE item-use .* kind=(\d+)', log)))),
        'injected_item_kinds': sorted(set(map(int, re.findall(r'PROBE fixture-used .* kind=(\d+)', log)))),
    }
destination = ROOT/'docs/gameplay-validation.json'
destination.write_text(json.dumps(results, indent=2) + '\n', newline='\n')
print(f'Wrote asset-free results to {destination}')
