#!/usr/bin/env bash
set -euo pipefail
root=$(cd "$(dirname "$0")/.." && pwd)
stage=$(cat "$root/build/linux-stage-path.txt")
case "$stage" in /var/tmp/zybo-mkds-build.*) ;; *) echo 'Unexpected staging path'; exit 1;; esac
rsync -a "$root/software" "$root/scripts" "$root/tests" "$stage/"
cd "$stage"
python3 scripts/prepare_rasterix.py
cmake -S software -B build/rix-tests -DZYBO_BUILD_GAME=OFF -DZYBO_ENABLE_RASTERIX=ON \
    -DZYBO_RASTERIX_MODEL=ON -DCMAKE_BUILD_TYPE=Debug
cmake --build build/rix-tests -j4 > "$root/build/rix-model-build.log" 2>&1 || {
    tail -50 "$root/build/rix-model-build.log"; exit 1;
}
ctest --test-dir build/rix-tests --output-on-failure
