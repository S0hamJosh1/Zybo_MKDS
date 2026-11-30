#!/usr/bin/env bash
# Run the ARM Linux executable under QEMU user mode, NOT a DS emulator.
# This checks the native port without implying board performance or FPGA use.
set -euo pipefail
root=$(cd "$(dirname "$0")/.." && pwd)
if test "$#" -lt 1; then echo "Usage: $0 ROM_PATH [frames=600] [region=usa] [press specifications...]"; exit 2; fi
rom=$(realpath "$1")
frames=${2:-600}
region=${3:-usa}
if test "$#" -ge 3; then shift 3; else set --; fi
cd "$root"
python3 scripts/check_rom.py "$rom" --region "$region"
source scripts/local_linux_tools.sh
stage=$(cat build/linux-stage-path.txt)
case "$stage" in /var/tmp/zybo-mkds-build.*) ;; *) echo 'Unexpected staging path'; exit 1;; esac
grep -qx 'ZYBO_HEADLESS:BOOL=ON' "$stage/build/arm/CMakeCache.txt" || { echo 'This is not a headless build'; exit 1; }
grep -qx "MKDS_REGION:STRING=$region" "$stage/build/arm/CMakeCache.txt" || { echo 'Build region mismatch'; exit 1; }
if test "${MKDS_RASTERIX:-0}" = 1; then
    grep -qx 'ZYBO_ENABLE_RASTERIX:BOOL=ON' "$stage/build/arm/CMakeCache.txt" || { echo 'RasterIX was not compiled in'; exit 1; }
    grep -qx 'ZYBO_RASTERIX_MODEL:BOOL=ON' "$stage/build/arm/CMakeCache.txt" || { echo 'Use the model build for QEMU; DMA requires the board'; exit 1; }
fi
mkdir -p "$root/artifacts/headless-$region"
out=$(mktemp -d "$root/artifacts/headless-$region/run.XXXXXX")
printf '%s\n' "$out" > "${MKDS_TEST_MARKER:-$root/build/last-headless-run.txt}"
printf '%q ' "$@" > "$out/input-arguments.txt"
printf '\nframes=%s region=%s\n' "$frames" "$region" >> "$out/input-arguments.txt"
printf 'MKDS_RASTERIX=%s\n' "${MKDS_RASTERIX:-0}" >> "$out/input-arguments.txt"
printf 'MKDS_EVERY=%s MKDS_RIX_STRICT=%s\n' "${MKDS_EVERY:-0}" "${MKDS_RIX_STRICT:-0}" >> "$out/input-arguments.txt"
printf 'MKDS_TEST_AI=%s MKDS_TEST_ITEMS=%s\n' "${MKDS_TEST_AI:-0}" "${MKDS_TEST_ITEMS:-0}" >> "$out/input-arguments.txt"
printf 'MKDS_FINISH_AT=%s MKDS_FINISH_EVERY=%s MKDS_FINISH_WIN=%s\n' "${MKDS_FINISH_AT:-0}" "${MKDS_FINISH_EVERY:-0}" "${MKDS_FINISH_WIN:-0}" >> "$out/input-arguments.txt"
cp "$stage/build/arm/mkds-upstream/mkds-headless" "$out/mkds-headless"
sha256sum "$out/mkds-headless" > "$out/executable.sha256"
ulimit -c 0
timeout "${MKDS_TEST_TIMEOUT:-180}" qemu-arm -cpu cortex-a9 -L /usr/arm-linux-gnueabihf \
    "$out/mkds-headless" "$rom" \
    --frames "$frames" --dump-every 100 --out "$out" --save "${MKDS_TEST_SAVE:-$out/test.sav}" "$@" \
    > "$out/run.log" 2>&1 || {
        result=$?; tail -50 "$out/run.log"; exit "$result";
    }
tail -20 "$out/run.log"
echo "Native ARM runtime test complete. Images/save/log remain in ignored $out."
