#!/usr/bin/env python3
"""Package checked ARM DMA exports and board launch files, never game data."""
import argparse
import hashlib
import json
from pathlib import Path
import subprocess
import zipfile
from source_fingerprint import fingerprint

ROOT = Path(__file__).resolve().parents[1]

def collect(binary_dir):
    if (binary_dir / 'source.sha256').read_text().strip() != fingerprint(ROOT):
        raise ValueError('Exported binaries predate current build inputs; rebuild before packaging')
    options = (binary_dir / 'build-options.txt').read_text()
    for option in ('ZYBO_HEADLESS:BOOL=OFF', 'ZYBO_GAME_TESTS:BOOL=OFF',
                   'ZYBO_ENABLE_RASTERIX:BOOL=ON', 'ZYBO_RASTERIX_MODEL:BOOL=OFF', 'MKDS_REGION:STRING=usa'):
        if option not in options.splitlines():
            raise ValueError(f'Unsafe or wrong export: require {option}')
    hashes = dict(line.split(None, 1)[::-1] for line in (binary_dir / 'SHA256SUMS').read_text().splitlines())
    result = {}
    for name in ('mkds-zybo', 'zybo_diagnostics', 'zybo_rix_smoke'):
        data = (binary_dir / name).read_bytes()
        if hashlib.sha256(data).hexdigest() != hashes.get(name):
            raise ValueError(f'Hash mismatch: {name}')
        if data[:6] != b'\x7fELF\x01\x01' or int.from_bytes(data[18:20], 'little') != 40:
            raise ValueError(f'Expected little-endian ARM32 ELF: {name}')
        result[f'opt/zybo-mkds/{name}'] = data
    result['build-options.txt'] = options.encode()
    for source, dest in [('linux/runtime/start-mkds', 'opt/zybo-mkds/start-mkds'),
                         ('linux/runtime/zybo-mkds.conf', 'etc/default/zybo-mkds'),
                         ('linux/runtime/zybo-mkds.service', 'etc/systemd/system/zybo-mkds.service'),
                         ('docs/BRINGUP.md', 'BRINGUP.md'), ('docs/DEPLOYMENT.md', 'DEPLOYMENT.md')]:
        result[dest] = (ROOT / source).read_bytes()
    return result

def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--binaries', type=Path, default=ROOT/'artifacts/software/rasterix-dma/mkds-zybo')
    p.add_argument('--output', type=Path, default=ROOT/'artifacts/phase2/zybo-board-software.zip')
    a = p.parse_args()
    files = collect(a.binaries)
    revision = subprocess.check_output(['git', 'rev-parse', 'HEAD'], cwd=ROOT, text=True).strip()
    dirty = subprocess.check_output(['git', 'status', '--porcelain', '--untracked-files=normal'], cwd=ROOT, text=True).strip()
    if dirty:
        raise SystemExit('Commit source changes before packaging; the bundle must identify a clean revision.')
    files['manifest.json'] = json.dumps({'source_revision': revision, 'target': 'Zybo Z7-10',
        'vivado_target': '2024.2', 'board_tested': False,
        'files': {name: hashlib.sha256(data).hexdigest() for name, data in sorted(files.items())}}, indent=2).encode()
    a.output.parent.mkdir(parents=True, exist_ok=True)
    with zipfile.ZipFile(a.output, 'w', zipfile.ZIP_DEFLATED) as z:
        for name, data in sorted(files.items()):
            info = zipfile.ZipInfo(name, date_time=(2024, 1, 1, 0, 0, 0))
            info.create_system = 3
            mode = 0o755 if name.startswith('opt/') else 0o644
            info.external_attr = (0o100000 | mode) << 16
            info.compress_type = zipfile.ZIP_DEFLATED
            z.writestr(info, data)
    print(f'Packaged {len(files)} asset-free files: {a.output}')
    print('No bitstream, XSA, kernel or boot image: build those in Vivado/PetaLinux first.')

if __name__ == '__main__':
    main()
