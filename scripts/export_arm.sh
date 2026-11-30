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
cp "$build/mkds-upstream/$binary" "$build/zybo_diagnostics" "$destination/"
files=("$binary" zybo_diagnostics)
if test "$variant" != reference; then
    cp "$build/zybo_rix_smoke" "$destination/"
    files+=(zybo_rix_smoke)
fi
grep -E '^(ZYBO_|MKDS_REGION:)' "$build/CMakeCache.txt" > "$destination/build-options.txt"
python3 "$(dirname "$0")/source_fingerprint.py" > "$destination/source.sha256"
(cd "$destination" && sha256sum "${files[@]}" > SHA256SUMS)
echo "Exported $variant binaries to $destination"
