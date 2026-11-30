#!/usr/bin/env bash
set -euo pipefail
root=$(cd "$(dirname "$0")/.." && pwd)
stage=$(cat "$root/build/linux-stage-path.txt")
case "$stage" in /var/tmp/zybo-mkds-build.*) ;; *) echo 'Unexpected staging path'; exit 1;; esac
test -d "$stage"
cd "$root"
source scripts/local_linux_tools.sh
rsync -a software scripts tests "$stage/"
cd "$stage"
python3 scripts/prepare_port.py
python3 scripts/prepare_rasterix.py
cmake -S software -B build/arm -DCMAKE_TOOLCHAIN_FILE=cmake/arm-linux-gnueabihf.cmake \
    -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF "$@"
cmake --build build/arm -j4 > "$root/build/arm-us-build.log" 2>&1 || {
    tail -60 "$root/build/arm-us-build.log"; exit 1;
}
mkdir -p "$root/artifacts/software"
binary=mkds-zybo
if grep -qx 'ZYBO_HEADLESS:BOOL=ON' build/arm/CMakeCache.txt; then binary=mkds-headless; fi
cp "build/arm/mkds-upstream/$binary" build/arm/zybo_diagnostics "$root/artifacts/software/"
tail -12 "$root/build/arm-us-build.log"
