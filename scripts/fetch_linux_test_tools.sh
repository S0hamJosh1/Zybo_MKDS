#!/usr/bin/env bash
# Download Ubuntu 22.04 compiler/emulator packages into ignored project storage.
# Does not install system packages, use sudo, or change apt sources.
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p build/tools/packages build/tools/linux
cd build/tools/packages
apt-get download clang-14 libclang-cpp14 libclang-common-14-dev libclang1-14 \
    qemu-user libcapstone4 liburing2
for package in ./*.deb; do
    dpkg-deb -x "$package" ../linux
done
echo 'Tools extracted under build/tools/linux (not committed).'
