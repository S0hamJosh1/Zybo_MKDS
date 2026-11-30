"""Elaborate the actual patched EF core with board parameters (not synthesis)."""
from pathlib import Path
import re
import os
import shutil
import subprocess

root = Path(__file__).resolve().parents[1]
stage = Path((root/'build/linux-stage-path.txt').read_text().strip())
rtl = stage/'third_party/RasterIX/rtl'
patched = stage/'build/prepared/RasterIX/rtl/RasterIX'
for name in ('prepare_rasterix.py', 'rasterix_effects.py', 'rasterix_shading.py', 'rasterix_postfog.py'):
    if (stage/'scripts'/name).read_bytes() != (root/'scripts'/name).read_bytes():
        raise SystemExit('Stale staging patches; run test_rasterix_model.sh first')
sources=[]
for relative in re.findall(r'^read_verilog\s+(\S+)', (rtl/'top/Xilinx/ArtyZ7-20/build.tcl').read_text(), re.M):
    src=(rtl/'top/Xilinx/ArtyZ7-20/synth'/relative).resolve()
    if src.suffix == '.vh' or src.name == 'Dvi.v' or 'core_dvi_framebuffer' in src.parts: continue
    if (patched/src.name).exists(): src=patched/src.name
    sources.append(str(src))
iv=os.environ.get('VERILATOR') or shutil.which('verilator')
if not iv: raise SystemExit('Install Verilator to elaborate the complete core')
command=[iv,'--lint-only','--language','1800-2017','-Wno-fatal','--top-module','RasterIX',
         '-I'+str(patched),'-I'+str(rtl/'RasterIX')]
for key,value in {'DATA_WIDTH':64,'STRB_WIDTH':8,'ID_WIDTH':6,'TMU_COUNT':1,'ENABLE_TEXTURE_CACHE':1,'TEXTURE_CACHE_SIZE':8192,
                  'TEXTURE_BUFFER_MAX_TEXTURE_SIZE':1024,'ENABLE_MIPMAPPING':0,
                  'ENABLE_TEXTURE_FILTERING':0,'ENABLE_RASTERIZER_FLOAT_INTERPOLATION':0,
                  'RASTERIZER_FIXPOINT_PRECISION':18}.items():
    command.append(f'-G{key}={value}')
command += sources + [str(p) for p in (root/'hardware/rtl').glob('ZyboDs*.v')]
log=root/'build/rasterix-elaboration.log'
with log.open('w') as out:
    result=subprocess.run(command,stdout=out,stderr=subprocess.STDOUT)
if result.returncode:
    print('\n'.join(line for line in log.read_text().splitlines() if '%Error' in line))
    raise SystemExit(f'Elaboration failed; details: {log}')
print('PASS patched RasterIX_EF elaboration; Vivado fit/timing still unverified')
