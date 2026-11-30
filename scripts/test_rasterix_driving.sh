#!/usr/bin/env bash
# Full frame coverage, fresh save, no fallback. ROM and images remain private.
set -euo pipefail
cd "$(dirname "$0")/.."
test "$#" = 1 || { echo "Usage: $0 /path/to/US.nds"; exit 2; }
export MKDS_RASTERIX=1 MKDS_RIX_STRICT=1 MKDS_RIX_TRACE=1 MKDS_EVERY=1
export MKDS_TEST_TIMEOUT=${MKDS_TEST_TIMEOUT:-900}
unset MKDS_TEST_SAVE
bash scripts/test_rom_headless.sh "$1" 4500 usa \
    --press 330:A:4 --press 650:A:4 --press 900:A:4 --press 1150:A:4 \
    --press 1400:A:4 --press 1650:A:4 --press 1900:A:4 --press 2150:A:4 \
    --press 2400:A:4 --press 2650:A:4 --press 3000:A:1500
python3 - <<'PY'
from pathlib import Path
import re
folder=Path(Path('build/last-headless-run.txt').read_text().strip())
log=(folder/'run.log').read_text()
m=re.search(r'RasterIX summary: rendered=(\d+) geometry=(\d+) clears=(\d+) driving=(\d+) fallback=(\d+)',log)
assert m, 'Missing renderer summary'
rendered,geometry,clears,driving,fallback=map(int,m.groups())
assert rendered==4501 and geometry+clears==rendered, 'Incomplete frame coverage'
assert driving>=1000 and fallback==0, 'Driving did not complete without fallback'
assert re.search(r'driving=1 .*modes=\d+,\d+,\d+,[1-9]',log), 'No race shadows exercised'
print(f'PASS: {rendered} rendered snapshots, {driving} driving snapshots, zero fallback')
PY
