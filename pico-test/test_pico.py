"""Builds Pico on this computer, makes sample WAVs, and measures it."""
import glob
import lzma
import os
import re
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
LIB = os.path.join(HERE, '..', 'pico-src', 'pico', 'lib')
LANG = os.path.join(HERE, '..', 'pico-src', 'pico', 'lang')
OUT = os.path.join(HERE, 'build')
sys.path.insert(0, os.path.dirname(HERE))
import find_tools


def run(*args, **kw):
    return subprocess.run(args, capture_output=True, text=True, **kw)


os.makedirs(OUT, exist_ok=True)
objects = []
for source in sorted(glob.glob(os.path.join(LIB, '*.c'))):
    obj = os.path.join(OUT, os.path.basename(source)[:-2] + '.obj')
    r = run(find_tools.llvm('clang'), '-Os', '-w', '-D_CRT_SECURE_NO_WARNINGS',
            '-ffunction-sections', '-fdata-sections', '-I', LIB,
            '-I', os.path.join(HERE, 'compat'),
            '-c', source, '-o', obj)
    if r.returncode:
        sys.exit(f'compile failed: {source}\n{r.stderr[:3000]}')
    objects.append(obj)
exe = os.path.join(OUT, 'pico_say.exe')
r = run(find_tools.llvm('clang'), '-Os', '-D_CRT_SECURE_NO_WARNINGS', '-I', LIB,
        '-I', os.path.join(HERE, 'compat'),
        os.path.join(HERE, 'pico_say.c'), *objects, '-o', exe)
if r.returncode:
    sys.exit('link failed\n' + r.stderr[:3000])

# Code and data size: allocated sections of all engine objects (upper bound,
# since unused functions are still counted).
sizes = {}
for obj in objects:
    text = run(find_tools.llvm('llvm-readobj'), '--sections', obj).stdout
    for name, size in re.findall(
            r'Name: (\.[a-z]+).*?\n.*?\n.*?\n\s*RawDataSize: (\d+)', text, re.S):
        if name in ('.text', '.rdata', '.data', '.bss'):
            sizes[name] = sizes.get(name, 0) + int(size)
data = b''.join(open(os.path.join(LANG, n), 'rb').read()
                for n in ('en-US_ta.bin', 'en-US_lh0_sg.bin'))
code = b''.join(open(o, 'rb').read() for o in objects)
print('engine sections (bytes):', sizes)
engine = sum(v for k, v in sizes.items() if k != '.bss')
print(f'engine code+constants: {engine:,}')
print(f'voice data:            {len(data):,}')
print(f'total:                 {engine + len(data):,}')
print(f'voice data xz:         {len(lzma.compress(data, preset=9)):,}')

# Outside functions the engine needs (not defined by any engine object).
defined, wanted = set(), set()
for obj in objects:
    for line in run(find_tools.llvm('llvm-nm'), obj).stdout.splitlines():
        kind, name = line.split()[-2:]
        (wanted if kind == 'U' else defined).add(name)
print('needs from outside:', ', '.join(sorted(wanted - defined)))

samples = {
    'normal': 'Ubuntu 24.04 desktop, A M D 64. Windows 11. Memory test.',
    'fast': '<speed level="200">Ubuntu 24.04 desktop, A M D 64. '
            'Windows 11. Memory test.</speed>',
    'filename': 'ubuntu-24.04.1-desktop-amd64.iso',
}
for name, text in samples.items():
    r = run(exe, '2500000', LANG, os.path.join(OUT, name + '.wav'), text)
    print(f'{name}: exit {r.returncode} {r.stdout.strip()} {r.stderr.strip()}')

# Smallest working-memory block that still speaks all the samples.
low, high = 0, 2500000
while high - low > 4096:
    mid = (low + high) // 2
    ok = all(run(exe, str(mid), LANG, os.path.join(OUT, 'memory.wav'),
                 t).returncode == 0 for t in samples.values())
    low, high = (low, mid) if ok else (mid, high)
print(f'smallest working memory that passed these samples: about {high:,} bytes')
