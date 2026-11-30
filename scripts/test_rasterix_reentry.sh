#!/usr/bin/env bash
# Fresh save -> first race -> pause/quit -> another cup -> fog-enabled driving.
# Every snapshot must render; this is ARM/QEMU model coverage, not FPGA timing.
set -euo pipefail
cd "$(dirname "$0")/.."
test "$#" = 1 || { echo "Usage: $0 /path/to/US.nds"; exit 2; }
export MKDS_RASTERIX=1 MKDS_RIX_STRICT=1 MKDS_RIX_TRACE=1 MKDS_EVERY=1
export MKDS_TEST_TIMEOUT=${MKDS_TEST_TIMEOUT:-1800}
export MKDS_TEST_MARKER=build/last-reentry-run.txt
unset MKDS_TEST_SAVE
bash scripts/test_rom_headless.sh "$1" 7800 usa \
    --press 330:A:4 --press 650:A:4 --press 900:A:4 --press 1150:A:4 \
    --press 1400:A:4 --press 1650:A:4 --press 1900:A:4 --press 2150:A:4 \
    --press 2400:A:4 --press 2650:A:4 --press 3000:A:900 \
    --press 4000:S:4 --press 4200:d:4 --press 4400:A:4 --press 4600:A:4 \
    --press 4900:A:4 --press 5200:A:4 --press 5450:A:4 --press 5700:A:4 \
    --press 5950:r:4 --press 6200:A:4 --press 6450:A:4 --press 6800:A:1000
python3 - <<'PY'
from pathlib import Path
import re
folder=Path(Path('build/last-reentry-run.txt').read_text().strip())
log=(folder/'run.log').read_text()
assert 'done after 7800 frames' in log
m=re.search(r'RasterIX summary: rendered=(\d+) geometry=(\d+) clears=(\d+) driving=(\d+) fallback=(\d+)',log)
assert m, 'Missing summary'
rendered,geometry,clears,driving,fallback=map(int,m.groups())
assert rendered==7801 and geometry+clears==rendered and fallback==0
frames=[tuple(map(int,m)) for m in re.findall(r'RIX frame=(\d+) scene=(\d+) driving=(\d+)',log)]
assert len(frames)==7801 and all(f[0]==i+1 for i,f in enumerate(frames)), 'Missing or repeated frame'
assert any(f<4000 and d for f,s,d in frames), 'First race never started'
assert any(4500<f<6000 and s==1 for f,s,d in frames), 'Did not return to selection'
assert sum(f>6800 and d for f,s,d in frames)>=400, 'Second race never became playable'
effects=re.search(r'RasterIX effects: toon_frames=(\d+) fog_frames=(\d+)',log)
assert effects and int(effects[2])>=300, 'Fog-enabled course was not exercised'
print(f'PASS race re-entry: {rendered} snapshots, {driving} driving, {effects[2]} fog, zero fallback')
PY
