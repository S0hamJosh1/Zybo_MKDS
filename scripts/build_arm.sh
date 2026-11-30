#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
cmake -S software -B build/arm \
    -DCMAKE_TOOLCHAIN_FILE=cmake/arm-linux-gnueabihf.cmake \
    -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF
cmake --build build/arm -j4
