#!/usr/bin/env python3
"""Regress nearest-neighbor DDR fetches through the prepared RasterIX core.

Run prepare_rasterix.py first. Requires Verilator 5.026+ and a C++ toolchain.
Set VERILATOR to override the simulator executable.
"""
from pathlib import Path
import re
import os
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]


def main():
    prepared = ROOT / 'build/prepared/RasterIX/rtl/RasterIX'
    upstream = ROOT / 'third_party/RasterIX/rtl'
    work = ROOT / 'build/texture-fetch-regression'
    work.mkdir(parents=True, exist_ok=True)
    compiler = os.environ.get('VERILATOR', 'verilator')

    # Use the same pinned source list and prepared-module substitution as Vivado.
    synth = upstream / 'top/Xilinx/ArtyZ7-20/synth'
    sources = []
    for line in (synth.parent / 'build.tcl').read_text().splitlines():
        match = re.match(r'^read_verilog\s+(\S+)', line)
        if not match:
            continue
        source = (synth / match[1]).resolve()
        if source.suffix == '.vh' or source.name == 'Dvi.v':
            continue
        if source.parent == upstream / 'RasterIX':
            source = prepared / source.name
        sources.append(source)
    sources += sorted((ROOT / 'hardware/rtl').glob('*.v'))
    sources.append(ROOT / 'tests/tb_texture_fetch.v')
    core = prepared / 'RasterIXRenderCore.v'
    fixed = core.read_text()
    original_gate = fixed
    for tmu in (0, 1):
        gate = f'wire textureCacheEnableTmu{tmu} ='
        if fixed.count(gate) != 1 or f'{gate} ENABLE_TEXTURE_FILTERING' in fixed:
            raise SystemExit('Prepared texture-fetch fix is missing; run prepare_rasterix.py')
        original_gate = original_gate.replace(gate, f'{gate} ENABLE_TEXTURE_FILTERING &&')
    baseline = work / 'RasterIXRenderCore-original-gate.v'
    baseline.write_text(original_gate)
    includes = [prepared, upstream / 'RasterIX', upstream / '3rdParty/core_dvi_framebuffer/src_v']
    for name, replacement in [('original-gate', baseline), ('fixed', core)]:
        temporary = tempfile.TemporaryDirectory(prefix='zybo-texture-fetch-')
        output = Path(temporary.name) / 'Vtb_texture_fetch'
        args = [compiler, '--binary', '--timing', '--language', '1800-2017', '-Wno-fatal', '-j', '4',
                '--top-module', 'tb_texture_fetch', '--Mdir', temporary.name]
        for include in includes:
            args += ['-I' + str(include)]
        args += [str(replacement if source == core else source) for source in sources]
        compile_result = subprocess.run(args, text=True, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        (work / f'{name}-compile.log').write_text(compile_result.stdout)
        if compile_result.returncode:
            print(compile_result.stdout)
            raise SystemExit(compile_result.returncode)
        result = subprocess.run([str(output)], cwd=temporary.name, text=True,
                                stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=60)
        (work / f'{name}-run.log').write_text(result.stdout)
        print(result.stdout, end='')
        if name == 'original-gate':
            if result.returncode == 0 or 'filtering=0 reads=0' not in result.stdout:
                raise SystemExit('Original gate did not reproduce the missing nearest-neighbor DDR read')
            print('PASS: regression reproduces the original missing-fetch failure')
        elif result.returncode:
            raise SystemExit(result.returncode)
        temporary.cleanup()


if __name__ == '__main__':
    main()
