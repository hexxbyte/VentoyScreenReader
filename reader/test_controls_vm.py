"""Stop, volume and speed keys, and choosing between several sound outputs, in
QEMU.

keys:   one sound card, PS/2 or USB keyboard. Control must stop speech, '-' and
        '=' must change the volume (checked in the recording), '9' and '0' must
        change the speed, and the arrows must still move through the menu.
cards:  three virtual sound cards, two of them sharing one controller, each
        recorded to its own file. Each must be offered with the speaker first,
        and after Enter the menu must be heard only on the chosen one.
Virtual machine and ordinary files only.
"""
import array
import os
import re
import shutil
import sys
import time

import test_long
import test_reader as reader

LONG = 'a-ubuntu-24.04.1-desktop-amd64-with-a-rather-long-name.iso'
failures = 0


def check(label, ok):
    global failures
    failures += not ok
    print(('PASS ' if ok else 'FAIL ') + label, flush=True)


def read_log():
    if not os.path.exists(os.path.join(reader.OUT, 'reader.log')):
        return []  # the virtual machine has not logged anything yet
    with open(os.path.join(reader.OUT, 'reader.log'), encoding='utf-8',
              errors='replace') as f:
        return [l.rstrip() for l in f if l.startswith('READER:')]


def samples(path):
    """Left channel of a QEMU WAV, whose length fields may be zero."""
    if not os.path.exists(path):
        return array.array('h')
    with open(path, 'rb') as f:
        data = f.read()[44:]
    return array.array('h', data[:len(data) // 4 * 4])[::2]


def peak(pcm):
    return max(map(abs, pcm), default=0)


def keys_test(label, devices):
    print(f'=== keys, {label} keyboard')
    os.environ['VM_ISO_NAMES'] = ';'.join([LONG, 'b-two.iso', 'c-three.iso'])
    os.environ['VM_VENTOY_JSON'] = os.path.join(reader.HERE, 'ventoy.json')
    reader.build()
    wav = os.path.join(reader.OUT, 'reader.wav')
    marks = {}

    def plan(key):
        def step(name, press, wait):
            lines, size = len(read_log()), os.path.getsize(wav)
            key(press, wait)
            marks[name] = (read_log()[lines:], size, os.path.getsize(wav))

        time.sleep(35)
        step('down', 'down', 7)      # b, at the starting volume
        step('quieter1', 'minus', 5)
        step('quieter2', 'minus', 5)
        step('louder1', 'equal', 5)
        step('louder2', 'equal', 5)
        step('louder3', 'equal', 5)
        step('up', 'up', 1.5)        # the long name starts...
        step('stop', 'ctrl', 5)      # ...and Control cuts it off
        step('after', 'down', 6)     # arrows still work
        for i in range(12):          # the volume stops at both ends
            key('minus', 0.4)
        time.sleep(4)
        marks['low'] = (read_log(), 0, 0)
        for i in range(12):
            key('equal', 0.4)
        time.sleep(4)
        # Speed: the menu is on 'b two'. Hear it again at each speed.
        step('faster1', '0', 5)
        step('faster2', '0', 5)
        step('fast_other', 'down', 5)
        step('fast_name', 'up', 5)
        for n in range(1, 5):
            step(f'slower{n}', '9', 5)
        step('slow_other', 'down', 5)
        step('slow_name', 'up', 5)
        step('back1', '0', 5)
        step('back2', '0', 5)
        step('normal_other', 'down', 5)
        step('normal_name', 'up', 5)
        lines = len(read_log())
        for i in range(12):          # the speed stops at both ends
            key('0', 0.4)
        time.sleep(4)
        marks['fastest'] = (read_log()[lines:], 0, 0)
        lines = len(read_log())
        for i in range(12):
            key('9', 0.4)
        time.sleep(4)
        marks['slowest'] = (read_log()[lines:], 0, 0)

    log = reader.boot(plan, devices=devices)
    shutil.copy(wav, os.path.join(reader.OUT, f'keys-{label}.wav'))
    pcm = samples(wav)
    check('one output: no question asked',
          any('only one sound output' in l for l in log) and
          not any('offering output' in l for l in log))

    def said(name):
        return [l for l in marks[name][0]
                if re.match(r'READER: (highlight|announce|volume|speed|stop key)', l)]

    check(f'down speaks the entry: {said("down")}',
          any('highlight b two' in l for l in said('down')))
    levels = [int(l.rsplit(' ', 1)[1]) for n in
              ('quieter1', 'quieter2', 'louder1', 'louder2', 'louder3')
              for l in marks[n][0] if l.startswith('READER: volume ')]
    check(f'minus and equals set volume {levels}', levels == [6, 5, 6, 7, 8])
    check('volume keys do not reach the menu',
          not any('highlight' in l for n in ('quieter1', 'louder3')
                  for l in marks[n][0]))
    # Loudness of each spoken "Volume N." in the recording (4 bytes a frame).
    peaks = [peak(pcm[(marks[n][1] - 44) // 4:(marks[n][2] - 44) // 4])
             for n in ('quieter1', 'quieter2', 'louder3')]
    check(f'recording is louder at 8 than 6 than 5 (peaks 6, 5, 8: {peaks})',
          peaks[2] > peaks[0] > peaks[1] > 0)
    stop = marks['stop'][0]
    check(f'Control stops speech in progress: {stop}',
          'READER: stop key' in stop and
          any('interrupted playback' in l for l in stop))
    check('nothing more is spoken after Control',
          not any('generated' in l for l in stop))
    added = (marks['stop'][2] - marks['stop'][1]) / 4 / 44100
    check(f'recording grew only {added:.2f} s in the 5 s after Control',
          added < 0.5)
    check(f'arrows still work: {said("after")}',
          any('highlight b two' in l for l in said('after')))
    volumes = [int(l.rsplit(' ', 1)[1]) for l in log
               if l.startswith('READER: volume ')]
    low = [int(l.rsplit(' ', 1)[1]) for l in marks['low'][0]
           if l.startswith('READER: volume ')]
    check(f'volume limits: lowest {min(low)}, highest {max(volumes)}, '
          f'last {volumes[-1]}', min(low) == 1 and max(volumes) == 10 and
          volumes[-1] == 10)

    def speeds(*names):
        return [int(l.rsplit(' ', 1)[1]) for n in names
                for l in marks[n][0] if l.startswith('READER: speed ')]

    def length(name):
        """Samples of speech generated for 'b two' during this step."""
        found = [int(m[1]) for l in marks[name][0] if (m := re.match(
            r'READER: generated samples=(\d+) hash=\d+ text=b two$', l))]
        return found[-1] if found else 0

    steps = ('faster1', 'faster2', 'slower1', 'slower2', 'slower3', 'slower4',
             'back1', 'back2')
    check(f'9 and 0 set the speed {speeds(*steps)}',
          speeds(*steps) == [4, 5, 4, 3, 2, 1, 2, 3])
    check('speed keys do not reach the menu',
          not any('highlight' in l for n in steps for l in marks[n][0]))
    fast, slow, normal, first = (length(n) for n in
                                 ('fast_name', 'slow_name', 'normal_name', 'after'))
    check(f'the name is shorter when faster and longer when slower '
          f'(samples: speed 5 {fast}, 3 {normal}, 1 {slow})',
          0 < fast < normal < slow)
    check(f'back at speed 3 it is as long as before ({first} then {normal})',
          first == normal)
    top, bottom = speeds('fastest'), speeds('slowest')
    check(f'speed limits: highest {max(top)}, lowest {min(bottom)}',
          max(top) == 10 and top[-1] == 10 and
          min(bottom) == 1 and bottom[-1] == 1)


# QEMU codecs: hda-output is line out, hda-micro has a speaker. The first two
# share one controller; the third has its own.
CARDS = ['-device', 'ich9-intel-hda,id=one',
         '-device', 'hda-output,bus=one.0,cad=0,audiodev=w0',
         '-device', 'hda-micro,bus=one.0,cad=1,audiodev=w1',
         '-device', 'intel-hda,id=two',
         '-device', 'hda-duplex,bus=two.0,audiodev=w2']
for n in range(3):
    CARDS = ['-audiodev', f'wav,id=w{n},path=card{n}.wav,out.frequency=48000'] + CARDS


def cards_test(label, presses_on):
    """Press Enter while the output number 'presses_on' is offered
    (None: never press it)."""
    print(f'=== cards: {label}')
    os.environ.pop('VM_ISO_NAMES', None)
    os.environ['VM_VENTOY_JSON'] = os.path.join(reader.HERE, 'ventoy.json')
    reader.build()
    paths = [os.path.join(reader.OUT, f'card{n}.wav') for n in range(3)]
    for path in paths + [os.path.join(reader.OUT, 'reader.wav')]:
        if os.path.exists(path):
            os.remove(path)
    sizes = {}

    def size(path):
        return os.path.getsize(path) if os.path.exists(path) else 0

    def plan(key):
        deadline = time.time() + 200
        if presses_on:
            while not any(l == f'READER: offering output {presses_on}'
                          for l in read_log()):
                assert time.time() < deadline, 'output never offered'
                time.sleep(0.1)
            time.sleep(1.0)
            key('ret', 0)
        else:
            while not any('no choice made' in l for l in read_log()):
                assert time.time() < deadline + 100, 'never gave up'
                time.sleep(0.5)
        time.sleep(30)
        sizes['before'] = [size(p) for p in paths]
        for name in ('down', 'down', 'up'):
            key(name, 6)
        sizes['after'] = [size(p) for p in paths]

    log = reader.boot(plan, sound=CARDS)
    found = [l for l in log if 'found output' in l]
    offered = [l.split('announce ', 1)[1] for l in log
               if 'announce Sound output' in l]
    print('  outputs found:', [f.split('output on ')[1] for f in found])
    for text in offered[:len(found)]:
        print('  offered:', text)
    check('more than one output found', len(found) > 1)
    check('a speaker is offered first', bool(offered) and ', speaker.' in offered[0])
    check('no playback or setup failures',
          not any(re.search(r'(audio setup|playback) failed', l) for l in log))
    for line in sorted({l for l in log if 'released output' in l}):
        print('  ' + line)
    heard = [peak(samples(p)) for p in paths]
    check(f'sound reached every card while choosing (peaks {heard})'
          if not presses_on else f'peaks per card {heard}',
          all(v > 500 for v in heard) if not presses_on else any(heard))
    grew = [b - a for a, b in zip(sizes['before'], sizes['after'])]
    check(f'menu speech went to exactly one card (bytes added: {grew})',
          sum(g > 100000 for g in grew) == 1)
    check('menu spoken afterwards',
          [l.split('highlight ')[1] for l in log if 'highlight ' in l][-3:] ==
          ['bravo', 'charlie', 'bravo'])
    if presses_on:
        check(f'chose output {presses_on}',
              f'READER: chose output {presses_on}' in log)
        check('Enter did not reach the boot menu',
              not any('highlight Boot in normal mode' in l for l in log))
    else:
        rounds = len(offered) / len(found)
        check(f'gave up after {rounds:g} round(s)', rounds == 1)
    for n, path in enumerate(paths):
        if os.path.exists(path):
            shutil.copy(path, os.path.join(reader.OUT, f'{label}-card{n}.wav'))
    return grew


which = sys.argv[1:] or ['keys', 'cards']
if 'keys' in which:
    keys_test('ps2', ())
    keys_test('usb', ['-device', 'qemu-xhci', '-device', 'usb-kbd'])
if 'cards' in which:
    first = cards_test('first', 1)
    third = cards_test('third', 3)
    check('choosing a different output sends sound to a different card',
          [g > 100000 for g in first] != [g > 100000 for g in third])
    cards_test('nochoice', None)
print(f'TOTAL FAILURES: {failures}')
sys.exit(1 if failures else 0)
