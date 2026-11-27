"""Boots a real Linux image (Alpine) through the reader and Ventoy in QEMU.

Checks that the menus are spoken, that the reader stops when the operating
system takes over, that the sound card then goes quiet, and that the running
Linux system answers over the serial port.
No physical drive is opened and the virtual machine has no network.
"""
import os
import sys
import time

import test_reader as reader

ISO = os.path.join(reader.ROOT, 'alpine-release', 'alpine-virt-3.24.4-x86_64.iso')
sizes = []


def plan(key):
    def type_line(text):
        names = {' ': 'spc', '-': 'minus', '/': 'slash', '>': 'shift-dot', '.': 'dot'}
        for c in text:
            if c.isupper():
                c = 'shift-' + c.lower()
            key(names.get(c, c), 0.15, hold_ms=30)
        key('ret', 2)

    wav = os.path.join(reader.OUT, 'reader.wav')
    time.sleep(40)
    key('down', 8)   # alpha -> alpine
    key('ret', 8)    # Ventoy's boot mode submenu
    key('ret', 90)   # boot in normal mode
    type_line('root')
    time.sleep(5)
    sizes.append(os.path.getsize(wav))
    time.sleep(15)
    sizes.append(os.path.getsize(wav))
    type_line('uname -sr > /dev/ttyS0')
    time.sleep(3)


def check(label, ok):
    print(('PASS ' if ok else 'FAIL ') + label, flush=True)
    return not ok


os.environ['VM_REAL_ISO'] = ISO
os.environ['VM_VENTOY_JSON'] = os.path.join(reader.HERE, 'ventoy.json')
reader.build()
log = reader.boot(plan)
with open(os.path.join(reader.OUT, 'serial.log'), errors='replace') as f:
    serial = f.read()
spoken = [l.split('text=', 1)[1] for l in log if 'READER: generated' in l]
takeover = [i for i, l in enumerate(log) if 'stopped for operating system' in l]
print('phrases sent to speech:', spoken)
failures = 0
failures += check('image and boot mode entries spoken',
                  any(s.startswith('alpine virt') for s in spoken) and
                  'Boot in normal mode' in spoken)
failures += check('reader stopped once for operating system start', len(takeover) == 1)
failures += check('nothing logged by the reader after that',
                  bool(takeover) and takeover[0] == len(log) - 1)
failures += check(f'recording stopped growing after boot ({sizes})',
                  len(sizes) == 2 and sizes[0] == sizes[1])
answer = [l for l in serial.splitlines() if l.startswith('Linux ') and '-virt' in l]
failures += check(f'running Linux answered: {answer}', len(answer) == 1)
sys.exit(1 if failures else 0)
