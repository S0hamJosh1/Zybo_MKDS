#!/usr/bin/env python3
"""Reject game objects calling Linux wide-char functions with the DS 16-bit ABI."""
import argparse
import re
import subprocess

p = argparse.ArgumentParser(description=__doc__)
p.add_argument('game_archive')
p.add_argument('--nm', default='arm-linux-gnueabihf-nm')
a = p.parse_args()
output = subprocess.check_output([a.nm, '-u', a.game_archive], text=True)
symbols = re.findall(r'\bU\s+(\S+)', output)
unsafe = sorted(set(s for s in symbols if re.match(
    r'^(wcs|wmem|wctomb|wcrtomb|mbrtowc|mbstowcs|mbsrtowcs|swprintf|vswprintf|[fv]*wprintf|[fv]*wscanf)', s)))
if unsafe: raise SystemExit('Unsafe host wide-character references: ' + ', '.join(unsafe))
bridged = sorted(set(s for s in symbols if re.match(r'^port_(wcs|wmem|wctomb|mbstowcs|swprintf|vswprintf)', s)))
if not bridged: raise SystemExit('Expected the explicit 16-bit port_* ABI bridge')
print('PASS: game archive has no direct host wide-character references; bridges: ' + ', '.join(bridged))
print('Mixed-width ELF attribute warnings remain visible; this audits calls, not every data layout.')
