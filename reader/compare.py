"""Checks the last run's speech against Windows with one persistent Pico engine,
for every phrase generated before the first mid-generation cancellation."""
import glob
import os
import re
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
sys.path.insert(0, ROOT)
import find_tools

exe = os.path.join(HERE, 'build', 'pico_sequence.exe')
lib = os.path.join(ROOT, 'pico-src', 'pico', 'lib')
objects = glob.glob(os.path.join(ROOT, 'pico-test', 'build', 'pico*.obj'))
objects = [o for o in objects if not o.endswith('pico_say.obj')]
subprocess.run([find_tools.llvm('clang'), '-Os', '-D_CRT_SECURE_NO_WARNINGS', '-I' + lib,
                '-I' + os.path.join(ROOT, 'pico-test', 'compat'),
                os.path.join(HERE, 'pico_sequence.c'), *objects, '-o', exe], check=True)
uefi, cancelled = [], False
with open(os.path.join(HERE, 'build', 'reader.log'), errors='replace') as f:
    for line in f:
        if line.startswith('READER: cancelled generation'):
            cancelled = True
            break
        m = re.match(r'READER: generated samples=(\d+) hash=(\d+) text=(.*)', line.rstrip())
        if m:
            uefi.append((m[1], m[2], m[3]))
out = subprocess.run([exe, os.path.join(ROOT, 'pico-src', 'pico', 'lang'),
                      *[u[2] for u in uefi]], capture_output=True, text=True, check=True).stdout
windows = [tuple(l.split(' ', 2)) for l in out.splitlines()]
same = sum(a == b for a, b in zip(uefi, windows))
print(f'{same} of {len(uefi)} phrases identical (length and hash), '
      f'before the first cancellation: {cancelled}')
sys.exit(0 if same == len(uefi) == len(windows) else 1)
