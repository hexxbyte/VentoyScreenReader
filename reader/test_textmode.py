"""Does reader\ventoy.json make Ventoy start in text mode, with no F7?

Run 1 uses the settings file: menu entries must be spoken without pressing F7.
Run 2 (control) has no settings file: the graphical menu gives no text, so the
reader must give the F7 hint, and F7 must then work.
No physical drive is opened and the virtual machine has no network.
"""
import os
import shutil
import sys
import time

import test_reader as reader


def run(with_settings, plan):
    if with_settings:
        os.environ['VM_VENTOY_JSON'] = os.path.join(reader.HERE, 'ventoy.json')
    else:
        os.environ.pop('VM_VENTOY_JSON', None)
    reader.build()
    log = reader.boot(plan)
    name = 'textmode-auto' if with_settings else 'textmode-control'
    for ext in ('log', 'wav'):
        shutil.copy(os.path.join(reader.OUT, 'reader.' + ext),
                    os.path.join(reader.OUT, f'{name}.{ext}'))
    return log


def no_f7(key):
    time.sleep(40)  # past the 20 s hint time
    for name in ('down', 'down', 'up'):
        key(name, 6)


def f7_after_hint(key):
    time.sleep(40)
    key('f7', 10)
    key('down', 6)


def names(log):
    return [l.split('highlight ', 1)[1] for l in log if 'highlight ' in l]


def check(label, ok):
    print(('PASS ' if ok else 'FAIL ') + label, flush=True)
    return not ok


auto = run(True, no_f7)
control = run(False, f7_after_hint)
failures = 0
failures += check(f'with ventoy.json, spoken without F7: {names(auto)}',
                  names(auto) == ['alpha', 'bravo', 'charlie', 'bravo'])
failures += check('with ventoy.json, no F7 hint',
                  not any('F7 hint' in l for l in auto))
hint = [i for i, l in enumerate(control) if 'F7 hint' in l]
first = [i for i, l in enumerate(control) if 'highlight ' in l]
failures += check('control: hint given before any menu text',
                  len(hint) == 1 and bool(first) and hint[0] < first[0])
failures += check(f'control: F7 then works: {names(control)}',
                  names(control) == ['alpha', 'bravo'])
sys.exit(1 if failures else 0)
