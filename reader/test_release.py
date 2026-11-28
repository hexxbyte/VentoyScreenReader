"""Boots the PACKAGED files (release build, no debug output) with real Ventoy.

With no log to rely on, the recording is searched for the expected speech.
Virtual machine and ordinary files only.
"""
import array
import os
import subprocess
import sys
import time

import test_long
import test_reader as reader

FILES = os.path.join(reader.ROOT, 'dist', 'ventoy-screen-reader-0.1-test', 'files')
failures = 0


def check(label, ok):
    global failures
    failures += not ok
    print(('PASS ' if ok else 'FAIL ') + label, flush=True)


os.environ.pop('VM_ISO_NAMES', None)
os.environ.pop('VM_REAL_ISO', None)
os.environ['VM_VENTOY_JSON'] = os.path.join(reader.HERE, 'ventoy.json')
reader.run(sys.executable, '-I', os.path.join(reader.ROOT, 'logger', 'make_vm_disk.py'),
           os.path.join(reader.ROOT, 'ventoy-release', 'extracted', 'ventoy-1.1.18'),
           os.path.join(reader.OUT, 'reader.img'),
           os.path.join(FILES, 'BOOTX64.EFI'),
           'AUDIODXE.EFI=' + os.path.join(FILES, 'AUDIODXE.EFI'))
sizes = []


def plan(key):
    wav = os.path.join(reader.OUT, 'reader.wav')
    time.sleep(40)
    for name in ('down', 'down', 'up', 'minus', 'equal'):
        before = os.path.getsize(wav)
        key(name, 6)
        sizes.append(os.path.getsize(wav) - before)


log = reader.boot(plan, test_long.RATE)
with open(os.path.join(reader.OUT, 'reader.log'), 'rb') as f:
    raw = f.read()
check('release build wrote no reader log lines', not log and b'READER' not in raw)
check(f'every key produced sound (bytes added: {sizes})',
      len(sizes) == 5 and min(sizes) > 100000)

texts = ['Screen reader ready.', 'alpha', 'bravo', 'charlie', 'bravo']
expected_dir = os.path.join(reader.OUT, 'release-expected')
os.makedirs(expected_dir, exist_ok=True)
reader.run(reader.find_tools.llvm('clang'), '-Os', '-D_CRT_SECURE_NO_WARNINGS', '-I' + reader.LIB,
           '-I' + os.path.join(reader.ROOT, 'pico-test', 'compat'),
           'pico_sequence.c',
           *[os.path.join(reader.ROOT, 'pico-test', 'build', n) for n in
             os.listdir(os.path.join(reader.ROOT, 'pico-test', 'build'))
             if n.endswith('.obj') and n != 'pico_say.obj'],
           '-o', os.path.join(reader.OUT, 'pico_sequence.exe'))
subprocess.run([os.path.join(reader.OUT, 'pico_sequence.exe'),
                os.path.join(reader.ROOT, 'pico-src', 'pico', 'lang'), *texts],
               env=dict(os.environ, PCM_DIR=expected_dir), check=True,
               stdout=subprocess.DEVNULL)
with open(os.path.join(reader.OUT, 'reader.wav'), 'rb') as f:
    data = f.read()[44:]
pcm = array.array('h', data[:len(data) // 4 * 4])[::2]
recorded = test_long.envelope(pcm, test_long.RATE // 100)
# The recording is at volume 7, a fixed scaling the comparison ignores.
position = 0
for index, text in list(enumerate(texts))[1:]:
    with open(os.path.join(expected_dir, f'{index}.pcm'), 'rb') as f:
        expected = test_long.envelope(array.array('h', f.read()), 160)
    while expected and expected[-1] < 50:
        expected.pop()
    match = test_long.find(expected, recorded, pcm, position)
    at = match[0] if match else None
    check(f'"{text}" found complete in the recording'
          + (f' at {at / 100:.2f} s' if at is not None else ''), at is not None)
    if at is not None:
        position = at + len(expected) - 5
print(f'TOTAL FAILURES: {failures}')
sys.exit(1 if failures else 0)
