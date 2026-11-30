#!/usr/bin/env python3
"""Content identity of project inputs copied into the isolated ARM build."""
import hashlib
from pathlib import Path

def fingerprint(root):
    h = hashlib.sha256()
    files = [root / 'dependencies.lock.json']
    for name in ('software', 'scripts', 'config', 'linux'):
        files.extend(p for p in (root / name).rglob('*') if p.is_file()
                     and '__pycache__' not in p.parts and p.suffix != '.pyc')
    for p in sorted(files):
        h.update(p.relative_to(root).as_posix().encode() + b'\0')
        h.update(hashlib.sha256(p.read_bytes()).digest())
    return h.hexdigest()

if __name__ == '__main__':
    print(fingerprint(Path(__file__).resolve().parents[1]))
