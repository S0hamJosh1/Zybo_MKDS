#!/usr/bin/env bash
# Broader sampled-render coverage of a complete Grand Prix, alongside the strict
# every-frame finish/item tests. No forced laps, finishes, wins or unlocked saves.
set -euo pipefail
cd "$(dirname "$0")/.."
test "$#" = 1 || { echo "Usage: $0 /path/to/US.nds"; exit 2; }
root=$PWD
rom=$(realpath "$1")
python3 scripts/check_rom.py "$rom" --region usa
source scripts/local_linux_tools.sh
exported=artifacts/software/rasterix-model/mkds-headless
for option in ZYBO_HEADLESS:BOOL=ON ZYBO_GAME_TESTS:BOOL=ON ZYBO_RASTERIX_MODEL:BOOL=ON MKDS_REGION:STRING=usa; do
    grep -qx "$option" "$exported/build-options.txt" || { echo "Export requires $option"; exit 1; }
done
(cd "$exported" && sha256sum -c SHA256SUMS)
out=$(mktemp -d "$root/artifacts/headless-usa/cup.XXXXXX")
printf '%s\n' "$out" > build/last-cup-run.txt
cp "$exported/SHA256SUMS" "$out/executable.sha256"
cp "$exported/mkds-headless" "$out/mkds-headless"
expected=$(head -1 "$out/executable.sha256" | cut -d' ' -f1)
actual=$(sha256sum "$out/mkds-headless" | cut -d' ' -f1)
test "$actual" = "$expected" || { echo 'Export changed while copying; retry'; exit 1; }
press=()
for frame in 330 650 900 1150 1400 1650 1900 2150 2400 2650 3000; do press+=(--press "$frame:A:4"); done
for ((frame=15100; frame<60000; frame+=400)); do press+=(--press "$frame:A:4"); done
printf '%q ' "${press[@]}" > "$out/input-arguments.txt"
export MKDS_TEST_AI=1 MKDS_RASTERIX=1 MKDS_RIX_STRICT=1
unset MKDS_TEST_ITEMS MKDS_EVERY MKDS_RIX_TRACE MKDS_FINISH_AT MKDS_FINISH_EVERY MKDS_FINISH_WIN
ulimit -c 0
timeout "${MKDS_TEST_TIMEOUT:-3600}" qemu-arm -cpu cortex-a9 -L /usr/arm-linux-gnueabihf \
    "$out/mkds-headless" "$rom" --frames 60000 --dump-every 100 \
    --out "$out" --save "$out/test.sav" "${press[@]}" > "$out/run.log" 2>&1 || {
    result=$?; tail -30 "$out/run.log"; exit "$result";
}
python3 - "$out/run.log" <<'PY'
import re, sys
from pathlib import Path
log=Path(sys.argv[1]).read_text()
goals=set(re.findall(r'PROBE race run=\d+ course=(\d+) frame=\d+ lap=4 checkpoint=-?\d+ status=1 finish_ms=[1-9]\d*',log))
assert {'18','20','22','31'}.issubset(goals), f'Mushroom Cup courses incomplete: {goals}'
m=re.search(r'RasterIX summary: rendered=(\d+) geometry=(\d+) clears=(\d+) driving=(\d+) fallback=(\d+)',log)
assert m and int(m[5])==0 and int(m[4])>300, 'Missing rendered gameplay or nonzero fallback'
assert 'done after 60000 frames' in log, 'Run incomplete'
print(f'PASS: completed courses {sorted(goals)}, {m[1]} sampled/capture renders, zero fallback')
print('Sampled coverage only; inspect cup/results imagery separately.')
PY
