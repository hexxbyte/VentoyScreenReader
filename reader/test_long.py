"""Long-name playback test in QEMU with real Ventoy.

Each name is left to finish. The virtual sound card's recording is then checked
for every phrase's expected sound, from its beginning through its last half
second, so a cut-off ending cannot pass just because the driver reported done.
No physical drive is opened and the virtual machine has no network.
"""
import array
import math
import os
import re
import subprocess
import sys
import time

import test_reader as reader

NAMES = [
    'a-ubuntu-24.04.1-desktop-amd64.iso',
    'b-windows_11_25h2_english_x64_enterprise_eval.iso',
    'c-memtest.iso',
    'd-debian-13.1.0-amd64-netinst-firmware.iso',
]
RATE = 48000
PASS_WHOLE, PASS_ENDING = 0.95, 0.9
WAIT = 25


def plan(key):
    time.sleep(30)
    key('f7', WAIT)
    for name in ('down', 'down', 'down', 'up', 'up', 'up', 'down'):
        key(name, WAIT)
    # Interrupt long names early and after the 2.7 s ring has wrapped; the
    # long name chosen next must still play from start to end.
    key('down', 1.0)    # to c: short
    key('down', 1.0)    # to d: cut off early
    key('up', WAIT)     # to c
    key('up', 4.0)      # to b: cut off after the ring wraps
    key('up', WAIT)     # to a


def envelope(pcm, per_block):
    """Loudness (RMS) of each 10 ms block."""
    return [math.sqrt(sum(v * v for v in pcm[i:i + per_block]) / per_block)
            for i in range(0, len(pcm) - per_block + 1, per_block)]


def correlation(a, b):
    if len(a) != len(b) or not a:
        return 0.0
    ma, mb = sum(a) / len(a), sum(b) / len(b)
    top = sum((x - ma) * (y - mb) for x, y in zip(a, b))
    bottom = math.sqrt(sum((x - ma) ** 2 for x in a) *
                       sum((y - mb) ** 2 for y in b))
    return top / bottom if bottom else 0.0


def scores(expected, recorded, at):
    """(whole phrase, last half second) similarity at one position."""
    heard = recorded[at:at + len(expected)]
    return (correlation(expected, heard),
            correlation(expected[-50:], heard[-50:]))


def find(expected, recorded, first):
    """The EARLIEST place at or after 'first' where the complete phrase passes.
    Phrases repeat, so the best match overall may be a later copy. Returns
    None if there is no passing place."""
    head = expected[:150]
    for at in range(first, len(recorded) - len(expected) + 1):
        if correlation(head, recorded[at:at + len(head)]) <= 0.9:
            continue
        near = range(at, min(at + 20, len(recorded) - len(expected) + 1))
        best = max(near, key=lambda i: correlation(expected, recorded[i:i + len(expected)]))
        whole, ending = scores(expected, recorded, best)
        if whole > PASS_WHOLE and ending > PASS_ENDING:
            return best
    return None


def full_before_interrupt(lines, wanted, expected):
    """Did the phrase have time to be spoken in full before it was stopped?"""
    index = -1
    for line in lines:
        if line.startswith('READER: generated'):
            index += 1
        m = re.match(r'READER: interrupted playback, after ms=(\d+)', line)
        if m and index == wanted:
            return int(m[1]) > len(expected) * 10 + 100
    return True


def verify(lines):
    texts = [m[1] for m in (re.match(r'READER: generated .* text=(.*)', l)
                            for l in lines) if m]
    pcm_dir = os.path.join(reader.OUT, 'expected')
    os.makedirs(pcm_dir, exist_ok=True)
    reference = subprocess.run(
        [os.path.join(reader.OUT, 'pico_sequence.exe'),
         os.path.join(reader.ROOT, 'pico-src', 'pico', 'lang'), *texts],
        env=dict(os.environ, PCM_DIR=pcm_dir), capture_output=True, text=True,
        check=True).stdout.splitlines()
    uefi = [m.groups() for m in (re.match(
        r'READER: generated samples=(\d+) hash=(\d+) text=(.*)', l)
        for l in lines) if m]
    same = sum(tuple(w.split(' ', 2)) == u for w, u in zip(reference, uefi))
    print(f'generated speech identical to Windows: {same} of {len(uefi)}')

    with open(os.path.join(reader.OUT, 'reader.wav'), 'rb') as f:
        data = f.read()[44:]
    stereo = array.array('h', data[:len(data) // 4 * 4])
    recorded = envelope(stereo[::2], RATE // 100)
    # Phrases the next key press cut off are not expected to be complete.
    cut, index = set(), -1
    for line in lines:
        if line.startswith('READER: generated'):
            index += 1
        elif line.startswith('READER: interrupted'):
            cut.add(index)
    position, failures = 0, 0
    print('recording check (1.00 = same loudness shape as expected)')
    for index, text in enumerate(texts):
        with open(os.path.join(pcm_dir, f'{index}.pcm'), 'rb') as f:
            expected = envelope(array.array('h', f.read()), 160)
        while expected and expected[-1] < 50:  # ignore trailing silence
            expected.pop()
        # "Interrupted" during the trailing silence cuts no speech.
        if index in cut and not full_before_interrupt(lines, index, expected):
            print(f'  cut off by the next key (expected)  {text}')
            continue
        at = find(expected, recorded, position)
        if at is None:
            failures += 1
            print(f'  FAIL {len(expected) / 100:5.2f} s  no complete copy found  {text}')
            continue
        whole, ending = scores(expected, recorded, at)
        print(f'  PASS {len(expected) / 100:5.2f} s  at {at / 100:6.2f} s  '
              f'whole {whole:.2f}  last 0.5 s {ending:.2f}  {text}')
        position = at + len(expected) - 5
    return failures + (same != len(uefi))


if __name__ == '__main__':
    if sys.argv[1:] == ['--check-only']:  # re-check the last run's files
        with open(os.path.join(reader.OUT, 'reader.log'), errors='replace') as f:
            sys.exit(1 if verify([l.rstrip() for l in f
                                  if l.startswith('READER:')]) else 0)
    os.environ['VM_ISO_NAMES'] = ';'.join(NAMES)
    reader.build()
    reader.run(reader.find_tools.llvm('clang'), '-Os', '-D_CRT_SECURE_NO_WARNINGS', '-I' + reader.LIB,
               '-I' + os.path.join(reader.ROOT, 'pico-test', 'compat'),
               'pico_sequence.c',
               *[os.path.join(reader.ROOT, 'pico-test', 'build', n) for n in
                 os.listdir(os.path.join(reader.ROOT, 'pico-test', 'build'))
                 if n.endswith('.obj') and n != 'pico_say.obj'],
               '-o', os.path.join(reader.OUT, 'pico_sequence.exe'))
    log = reader.boot(plan, RATE)
    sys.exit(1 if verify(log) else 0)
