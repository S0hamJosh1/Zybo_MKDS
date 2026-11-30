#!/usr/bin/env bash
# Keep model executables separate from binaries that talk to the FPGA.
set -euo pipefail
build=${1:?build directory required}
output=${2:?output directory required}
variant=reference
if grep -qx 'ZYBO_ENABLE_RASTERIX:BOOL=ON' "$build/CMakeCache.txt"; then
    variant=rasterix-dma
    if grep -qx 'ZYBO_RASTERIX_MODEL:BOOL=ON' "$build/CMakeCache.txt"; then variant=rasterix-model; fi
fi
binary=mkds-zybo
if grep -qx 'ZYBO_HEADLESS:BOOL=ON' "$build/CMakeCache.txt"; then binary=mkds-headless; fi
destination="$output/$variant/$binary"
mkdir -p "$destination"
publish() {
    # QEMU can mmap a binary without Linux's native ETXTBSY protection. Never
    # truncate an export that a long-running test may still have mapped.
    local source=$1 name=$2 temporary
    temporary=$(mktemp "$destination/.$name.XXXXXX")
    cp "$source" "$temporary"
    chmod 755 "$temporary"
    mv -f "$temporary" "$destination/$name"
}
publish "$build/mkds-upstream/$binary" "$binary"
publish "$build/zybo_diagnostics" zybo_diagnostics
files=("$binary" zybo_diagnostics)
if test "$variant" != reference; then
    publish "$build/zybo_rix_smoke" zybo_rix_smoke
    files+=(zybo_rix_smoke)
fi
grep -E '^(ZYBO_|MKDS_REGION:)' "$build/CMakeCache.txt" > "$destination/build-options.txt"
python3 "$(dirname "$0")/source_fingerprint.py" > "$destination/source.sha256"
(cd "$destination" && sha256sum "${files[@]}" > SHA256SUMS)
echo "Exported $variant binaries to $destination"
