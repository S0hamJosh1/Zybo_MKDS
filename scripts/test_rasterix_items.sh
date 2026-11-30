#!/usr/bin/env bash
# Explicit grants of rare items; real AI input, item pools and effects execute them.
set -euo pipefail
cd "$(dirname "$0")/.."
test "$#" = 1 || { echo "Usage: $0 /path/to/US.nds"; exit 2; }
stage=$(cat build/linux-stage-path.txt)
grep -qx 'ZYBO_GAME_TESTS:BOOL=ON' "$stage/build/arm/CMakeCache.txt" || {
    echo 'Build headless with -DZYBO_GAME_TESTS=ON first'; exit 1;
}
export MKDS_TEST_AI=1 MKDS_TEST_ITEMS=1 MKDS_RASTERIX=1 MKDS_RIX_STRICT=1 MKDS_RIX_TRACE=1 MKDS_EVERY=1
export MKDS_TEST_TIMEOUT=${MKDS_TEST_TIMEOUT:-3600}
export MKDS_TEST_MARKER=build/last-items-run.txt
unset MKDS_TEST_SAVE MKDS_FINISH_AT MKDS_FINISH_EVERY MKDS_FINISH_WIN
bash scripts/test_rom_headless.sh "$1" 10000 usa \
    --press 330:A:4 --press 650:A:4 --press 900:A:4 --press 1150:A:4 \
    --press 1400:A:4 --press 1650:A:4 --press 1900:A:4 --press 2150:A:4 \
    --press 2400:A:4 --press 2650:A:4 --press 3000:A:4
python3 scripts/check_gameplay_log.py "$(cat "$MKDS_TEST_MARKER")/run.log" --frames 10000 --items
