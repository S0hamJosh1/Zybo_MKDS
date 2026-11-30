#!/usr/bin/env python3
"""Assert actual race progression and renderer coverage from private run logs."""
import argparse
import re
from pathlib import Path

def check(log, frames, finish=False, second_course=False, fixtures=False):
    matches = re.findall(r'RasterIX summary: rendered=(\d+) geometry=(\d+) clears=(\d+) driving=(\d+) fallback=(\d+)', log)
    assert len(matches) == 1, 'Expected one completed renderer summary'
    rendered, geometry, clears, driving, fallback = map(int, matches[0])
    assert rendered == frames + 1 and geometry + clears == rendered, 'Incomplete frame coverage'
    assert driving > 1000 and fallback == 0, 'Insufficient driving or software fallback'
    progress = [tuple(map(int, m)) for m in re.findall(
        r'PROBE race run=(\d+) course=(\d+) frame=(\d+) lap=(\d+) checkpoint=(-?\d+) status=(\d+) finish_ms=(\d+)', log)]
    if finish:
        goals = [p for p in progress if p[5] == 1 and p[6] > 0 and p[3] >= 4]
        assert goals, 'No normal three-lap finish'
        run, course = goals[0][:2]
        assert {1, 2, 3}.issubset({p[3] for p in progress if p[:2] == (run, course)}), 'Missing lap progression'
    if second_course:
        starts = re.findall(r'PROBE ai-start run=\d+ course=(\d+)', log)
        assert len(set(starts)) >= 2, 'No driving on a second course after results'
        second = next(int(s) for s in starts if s != starts[0])
        assert any(p[1] == second and p[2] >= 600 and p[3] >= 1 for p in progress), 'Second race did not advance'
    items = sorted(set(map(int, re.findall(r'PROBE item-use .* kind=(\d+)', log))))
    assert items, 'No item-use events'
    if fixtures:
        used = set(map(int, re.findall(r'PROBE fixture-used .* kind=(\d+) injected=1', log)))
        assert {8, 11, 12, 14, 15, 16}.issubset(used), f'Missing rare-item fixture use: {used}'
        effects = [int(x, 16) for x in re.findall(r'PROBE race .* effects=([0-9a-f]+)', log)]
        for mask, name in ((0x40, 'Star'), (0x80, 'Lightning shrink'), (0x10000000, 'Bullet Bill')):
            assert any(x & mask for x in effects), f'No player {name} effect state'
        assert re.search(r'driving=1 .*modes=\d+,\d+,[1-9]', log), 'No toon/highlight driving polygons'
    print(f'PASS: {rendered} snapshots, {driving} driving, zero fallback; item kinds {items}')
    print('Item-use events include opponents; this alone does not prove each effect was visible.')

if __name__ == '__main__':
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('log', type=Path)
    p.add_argument('--frames', type=int, required=True)
    p.add_argument('--finish', action='store_true')
    p.add_argument('--second-course', action='store_true')
    p.add_argument('--items', action='store_true')
    a = p.parse_args()
    check(a.log.read_text(), a.frames, a.finish, a.second_course, a.items)
