"""Ventoy's other menus, scrolling and error messages, through the reader.

Checks what is sent to speech after each key, then checks the recording for
every phrase that had time to finish (see test_long.py). Virtual machine and
ordinary files only; no network and no physical drive.
"""
import os
import re
import sys
import time

import test_long
import test_reader as reader

NAMES = [f'img-{n:02d}.iso' for n in range(1, 41)]
# key, seconds to wait, text that must be sent to speech
# (SILENT: nothing may be sent; None: no check)
SILENT = ''
STEPS = [('down', 4, 'img 02')]
STEPS += [('down', 4, f'img {n:02d}') for n in range(3, 20)]  # scrolls
STEPS += [
    ('end', 5, 'img 40'), ('home', 5, 'img 01'),
    ('f1', 90, 'Press ESC to return'), ('esc', 6, 'img 01'),
    ('f6', 14, 'ventoy grub.cfg NOT exist'), ('ret', 6, 'img 01'),
    ('ret', 6, 'Boot in normal mode'), ('down', 5, 'Boot in grub2 mode'),
    ('up', 5, 'Boot in normal mode'),
    ('ret', 50, 'No bootfile found for UEFI'),  # then Ventoy returns by itself
    ('down', 5, 'img 02'), ('esc', 6, SILENT),  # nothing changes on screen
    ('f4', 8, 'Search and boot Windows'), ('esc', 6, 'img 02'),
    ('f2', 6, 'Return'), ('down', 7, 'DISK'), ('ret', 6, 'Parent folder'),
    ('esc', 6, 'Return'), ('esc', 6, 'img 02'),
    ('f5', 7, 'Temporary Control Settings'), ('esc', 6, 'img 02'),
    ('f3', 7, 'Return to ListView'), ('down', 7, 'img 01'),
]
results = []


def plan(key):
    def spoken():
        with open(os.path.join(reader.OUT, 'reader.log'), encoding='utf-8',
                  errors='replace') as f:
            return [line.rstrip().split('text=', 1)[1] for line in f
                    if line.startswith('READER: generated')]

    time.sleep(35)
    for name, wait, want in STEPS:
        before = len(spoken())
        key(name, wait)
        results.append((name, want, spoken()[before:]))


os.environ['VM_ISO_NAMES'] = ';'.join(NAMES)
os.environ['VM_VENTOY_JSON'] = os.path.join(reader.HERE, 'ventoy.json')
reader.build()
reader.run(reader.find_tools.llvm('clang'), '-Os', '-D_CRT_SECURE_NO_WARNINGS', '-I' + reader.LIB,
           '-I' + os.path.join(reader.ROOT, 'pico-test', 'compat'),
           'pico_sequence.c',
           *[os.path.join(reader.ROOT, 'pico-test', 'build', n) for n in
             os.listdir(os.path.join(reader.ROOT, 'pico-test', 'build'))
             if n.endswith('.obj') and n != 'pico_say.obj'],
           '-o', os.path.join(reader.OUT, 'pico_sequence.exe'))
log = reader.boot(plan, test_long.RATE)
failures = 0
print('=== what each key sent to speech')
for name, want, said in results:
    ok = (want is None or (said == [] if want == SILENT else
                          any(want in text for text in said)))
    failures += not ok
    shown = [t[:70] for t in said]
    print(f'{"    " if want is None else "PASS" if ok else "FAIL"} {name:5} {shown}')
print('=== recording')
failures += test_long.verify(log)
print(f'TOTAL FAILURES: {failures}')
sys.exit(1 if failures else 0)
