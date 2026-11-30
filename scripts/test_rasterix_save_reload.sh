#!/usr/bin/env bash
# Re-open a prior test save, navigate the menus and reach driving. Preserve input.
set -euo pipefail
root=$(cd "$(dirname "$0")/.." && pwd)
cd "$root"
test "$#" = 2 || { echo "Usage: $0 /path/to/US.nds /path/to/prior-test.sav"; exit 2; }
test -f "$2" || { echo 'Missing save'; exit 1; }
savedir=$(mktemp -d "$root/build/save-reload.XXXXXX")
cp "$2" "$savedir/test.sav"
sha256sum "$2" > "$savedir/input-save.sha256"
export MKDS_RASTERIX=1 MKDS_RIX_STRICT=1 MKDS_RIX_TRACE=1 MKDS_EVERY=1
export MKDS_TEST_TIMEOUT=${MKDS_TEST_TIMEOUT:-1800}
export MKDS_TEST_MARKER=build/last-save-reload-run.txt MKDS_TEST_SAVE="$savedir/test.sav"
bash scripts/test_rom_headless.sh "$1" 3600 usa \
    --press 330:A:4 --press 650:A:4 --press 900:A:4 --press 1150:A:4 \
    --press 1400:A:4 --press 1650:A:4 --press 1850:r:4 --press 1900:A:4 \
    --press 2150:A:4 --press 2400:A:1200
sha256sum --check "$savedir/input-save.sha256"
python3 - <<'PY'
from pathlib import Path
import re
folder=Path(Path('build/last-save-reload-run.txt').read_text().strip())
log=(folder/'run.log').read_text()
assert 'done after 3600 frames' in log
m=re.search(r'RasterIX summary: rendered=(\d+) geometry=(\d+) clears=(\d+) driving=(\d+) fallback=(\d+)',log)
assert m, 'Missing summary'
n,g,c,d,f=map(int,m.groups())
assert n==3601 and n==g+c and d>=400 and f==0, 'Incomplete save-reload driving coverage'
print(f'PASS save reload: {n} snapshots, {d} driving, zero fallback; source save unchanged')
PY
