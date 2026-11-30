#!/usr/bin/env bash
# Compile only. Never loads a module or modifies the running kernel.
set -euo pipefail
root=$(cd "$(dirname "$0")/.." && pwd)
headers=${1:?Usage: check_dma_module.sh /path/to/prepared/kernel/build}
stage=$(mktemp -d /var/tmp/zybo-dma-check.XXXXXX)
cp "$root"/linux/recipes-modules/zybo-rix-dma/files/* "$stage/"
make -C "$stage" KERNEL_SRC="$headers" -j4
echo "Compile-only module: $stage/zybo_rix_dma.ko; not loaded and not a Zybo binary unless cross-built."
