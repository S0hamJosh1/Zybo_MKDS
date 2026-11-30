#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
if command -v iverilog >/dev/null; then
    iv=(iverilog); vv=vvp
else
    iv=(build/tools/iverilog/usr/bin/iverilog -B build/tools/iverilog/usr/lib/x86_64-linux-gnu/ivl)
    vv=build/tools/iverilog/usr/bin/vvp
fi
"${iv[@]}" -g2012 -s tb_ds_blend -o build/ds_blend.vvp hardware/rtl/ZyboDsBlend.v tests/tb_ds_blend.v
"$vv" build/ds_blend.vvp
