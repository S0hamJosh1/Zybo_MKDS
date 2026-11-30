#!/usr/bin/env bash
# Isolated build copy avoids slow Windows/OneDrive metadata access through WSL.
# Never includes ROMs, local assets, Git metadata, or old build artifacts.
set -euo pipefail
root=$(cd "$(dirname "$0")/.." && pwd)
stage=$(mktemp -d /tmp/zybo-mkds-build.XXXXXX)
printf '%s\n' "$stage" > "$root/build/linux-stage-path.txt"
cd "$root"
tar --exclude=.git -cf - software scripts tests config dependencies.lock.json \
    third_party/mkds-android third_party/RasterIX | tar -xf - -C "$stage"
cd "$stage"
echo "Isolated build: $stage"
cmake -S software -B build/arm -DCMAKE_TOOLCHAIN_FILE=cmake/arm-linux-gnueabihf.cmake \
    -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF
cmake --build build/arm -j4
mkdir -p "$root/artifacts/software"
cp build/arm/mkds-upstream/mkds-zybo build/arm/zybo_diagnostics "$root/artifacts/software/"
echo "ARM executables copied to artifacts/software. No board run has been performed."
