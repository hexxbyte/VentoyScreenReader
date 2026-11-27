"""Exploration: after each key, show what Ventoy wrote to the text screen
(copied to the virtual serial port by the firmware) next to what the reader
sent to speech.

usage: explore.py KEY[:SECONDS]...     (QEMU key names)
Virtual machine and ordinary files only.
"""
import os
import re
import sys
import time

import test_reader as reader

NAMES = [f'img-{n:02d}.iso' for n in range(1, 41)]


def screen_text(raw):
    """Serial bytes with terminal control codes turned into separators."""
    text = raw.decode('utf-8', 'replace')
    text = re.sub(r'\x1b\[[0-9;?=]*[A-Za-z]', '\n', text)
    text = re.sub(r'[─-╿|]+', ' ', text)
    parts = [re.sub(r' {2,}', '  ', p).strip() for p in re.split(r'[\r\n]+', text)]
    return [p for p in parts if p]


def main():
    os.environ['VM_ISO_NAMES'] = ';'.join(NAMES)
    os.environ['VM_VENTOY_JSON'] = os.path.join(reader.HERE, 'ventoy.json')
    reader.build()
    serial = os.path.join(reader.OUT, 'serial.log')
    log = os.path.join(reader.OUT, 'reader.log')
    if os.path.exists(serial):
        os.remove(serial)
    report = []

    def state():
        raw = open(serial, 'rb').read() if os.path.exists(serial) else b''
        lines = open(log, errors='replace').read().splitlines()
        return raw, [l.split('highlight ', 1)[1] for l in lines
                     if l.startswith('READER: highlight ')]

    def plan(key):
        time.sleep(35)
        raw, said = state()
        report.append(('(start)', screen_text(raw), said))
        for step in sys.argv[1:]:
            name, _, wait = step.partition(':')
            before_raw, before_said = state()
            key(name, float(wait or 2.5))
            raw, said = state()
            report.append((name, screen_text(raw[len(before_raw):]),
                           said[len(before_said):]))

    reader.boot(plan)
    with open(os.path.join(reader.OUT, 'explore.txt'), 'w', encoding='utf-8') as f:
        for name, shown, said in report:
            f.write(f'=== {name}\n  SPOKEN: {said}\n')
            for line in shown:
                f.write(f'  | {line[:150]}\n')


main()
