#!/usr/bin/env bash
# Cross-check the platform ABI under QEMU. Audio process spawning is tested on
# native Linux; QEMU user mode here does not install an ARM binfmt exec handler.
set -euo pipefail
cd "$(dirname "$0")/.."
source scripts/local_linux_tools.sh
stage=$(cat build/linux-stage-path.txt)
case "$stage" in /var/tmp/zybo-mkds-build.*) ;; *) echo 'Unexpected staging path'; exit 1;; esac
rsync -a software tests "$stage/"
cmake -S "$stage/software" -B "$stage/build/platform-arm" \
    -DCMAKE_SYSTEM_NAME=Linux -DCMAKE_SYSTEM_PROCESSOR=arm \
    -DCMAKE_C_COMPILER=arm-linux-gnueabihf-gcc -DCMAKE_BUILD_TYPE=Debug \
    -DZYBO_BUILD_GAME=OFF -DZYBO_ENABLE_RASTERIX=OFF -DBUILD_TESTING=ON
cmake --build "$stage/build/platform-arm" -j4
for name in test_pixels test_input test_save; do
    qemu-arm -cpu cortex-a9 -L /usr/arm-linux-gnueabihf "$stage/build/platform-arm/$name"
done
echo 'PASS: ARM32 pixel, input and save tests; audio transport/spawn tested on native Linux'
