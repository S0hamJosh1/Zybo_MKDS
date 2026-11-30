#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
python3 scripts/generate_config.py --check
python3 -m unittest discover -s tests -p 'test_*.py' -v
tclsh tests/check_tcl.tcl
cmake -S software -B build/host -DZYBO_BUILD_GAME=OFF -DCMAKE_BUILD_TYPE=Debug
cmake --build build/host -j4
ctest --test-dir build/host --output-on-failure
if command -v iverilog >/dev/null; then
    iverilog -g2012 -s tb_frame_swap -o build/frame_swap.vvp hardware/rtl/FrameSwapCdc.v tests/tb_frame_swap.v
    vvp build/frame_swap.vvp
elif test -x build/tools/iverilog/usr/bin/iverilog; then
    build/tools/iverilog/usr/bin/iverilog -B build/tools/iverilog/usr/lib/x86_64-linux-gnu/ivl \
        -g2012 -s tb_frame_swap -o build/frame_swap.vvp hardware/rtl/FrameSwapCdc.v tests/tb_frame_swap.v
    build/tools/iverilog/usr/bin/vvp build/frame_swap.vvp
else
    echo 'SKIP: FrameSwapCdc RTL simulation requires iverilog/vvp.'
fi
