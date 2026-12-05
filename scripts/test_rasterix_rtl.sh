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
"${iv[@]}" -g2012 -s tb_ds_toon -o build/ds_toon.vvp hardware/rtl/ZyboDsToon.v tests/tb_ds_toon.v
"$vv" build/ds_toon.vvp
"${iv[@]}" -g2012 -s tb_ds_fog -o build/ds_fog.vvp hardware/rtl/ZyboDsFog.v tests/tb_ds_fog.v
"$vv" build/ds_fog.vvp
stage=$(cat build/linux-stage-path.txt)
rix="$stage/third_party/RasterIX/rtl/RasterIX"
patched="$stage/build/prepared/RasterIX/rtl/RasterIX"
"${iv[@]}" -g2012 -s tb_texture_invalidate -o build/texture_invalidate_old.vvp \
    "$rix/TextureCacheDirectMappedController.v" tests/tb_texture_invalidate.sv
"$vv" build/texture_invalidate_old.vvp +BASELINE
"${iv[@]}" -g2012 -s tb_texture_invalidate -o build/texture_invalidate.vvp \
    "$patched/TextureCacheDirectMappedController.v" tests/tb_texture_invalidate.sv
"$vv" build/texture_invalidate.vvp
"${iv[@]}" -g2012 -I "$patched" -I "$rix" -s tb_ds_stencil -o build/ds_stencil.vvp \
    hardware/rtl/ZyboDsBlend.v hardware/rtl/ZyboDsFog.v tests/tb_ds_stencil.v "$patched/PerFragmentPipeline.v" \
    "$rix/../Float/rtl/float/ValueDelay.v" "$rix/TestFunc.v" "$rix/StencilOp.v" "$rix/LogicOp.v"
"$vv" build/ds_stencil.vvp
"${iv[@]}" -g2012 -I "$patched" -I "$rix" -s tb_ds_postfog -o build/ds_postfog.vvp \
    hardware/rtl/ZyboDsBlend.v hardware/rtl/ZyboDsFog.v tests/tb_ds_postfog.v "$patched/PerFragmentPipeline.v" \
    "$rix/../Float/rtl/float/ValueDelay.v" "$rix/TestFunc.v" "$rix/StencilOp.v" "$rix/LogicOp.v"
"$vv" build/ds_postfog.vvp
