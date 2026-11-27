"""Runs the packaged Install.ps1 and Uninstall.ps1 in folder mode against copies
of Ventoy's boot partition files. No drive or partition is touched.

The drive search and drive-letter steps are NOT covered: they need a real
Ventoy USB drive.
"""
import hashlib
import json
import lzma
import os
import shutil
import struct
import subprocess
import sys
import types

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
PACKAGE = os.path.join(ROOT, 'dist', 'ventoy-screen-reader-0.1-test')
WORK = os.path.join(HERE, 'build', 'installer')
failures = 0

source = open(os.path.join(ROOT, 'logger', 'make_vm_disk.py'), encoding='utf-8').read()
disk = types.ModuleType('disk')
exec(compile(source.replace('\nmain()\n', '\n'), 'disk', 'exec'), disk.__dict__)


def extract_boot_partition(target):
    """The files of Ventoy's real boot partition needed by the installer."""
    with open(os.path.join(ROOT, 'ventoy-release', 'extracted', 'ventoy-1.1.18',
                           'ventoy', 'ventoy.disk.img.xz'), 'rb') as f:
        image = bytearray(lzma.decompress(f.read()))
    fs = disk.Fat16(image)

    def cluster_of(directory, name):
        return struct.unpack_from('<H', image, fs.find(directory, name) + 26)[0]

    def content(directory, name):
        off = fs.find(directory, name)
        size = struct.unpack_from('<I', image, off + 28)[0]
        c, data = cluster_of(directory, name), b''
        while 2 <= c < 0xFFF8:
            data += bytes(image[fs.offset(c):fs.offset(c) + fs.csize])
            c = fs.get(c)
        return data[:size]

    boot = cluster_of(cluster_of(0, b'EFI        '), b'BOOT       ')
    files = {'EFI/BOOT/BOOTX64.EFI': content(boot, b'BOOTX64 EFI'),
             'grub/grub.cfg': content(cluster_of(0, b'GRUB       '), b'GRUB    CFG')}
    for name, data in files.items():
        write(os.path.join(target, name), data)
    os.makedirs(os.path.join(target, 'ventoy'), exist_ok=True)


def write(path, data):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, 'wb') as f:
        f.write(data)


def read(path):
    with open(path, 'rb') as f:
        return f.read()


def tree(folder):
    return {os.path.relpath(os.path.join(base, n), folder).replace('\\', '/'):
            hashlib.sha256(read(os.path.join(base, n))).hexdigest()
            for base, _, names in os.walk(folder) for n in names}


class Case:
    def __init__(self, name, settings=None):
        print(f'=== {name}', flush=True)
        self.dir = os.path.join(WORK, name.replace(' ', '-'))
        shutil.rmtree(self.dir, ignore_errors=True)
        self.boot = os.path.join(self.dir, 'boot part')  # a space on purpose
        self.data = os.path.join(self.dir, 'data part')
        extract_boot_partition(self.boot)
        os.makedirs(self.data)
        self.loader = os.path.join(self.boot, 'EFI', 'BOOT', 'BOOTX64.EFI')
        self.orig = os.path.join(self.boot, 'EFI', 'BOOT', 'BOOTORIG.EFI')
        self.json = os.path.join(self.data, 'ventoy', 'ventoy.json')
        if settings is not None:
            write(self.json, settings)
        self.ventoy = read(self.loader)
        self.before = (tree(self.boot), tree(self.data))

    def run(self, script, package=PACKAGE, extra=('-Yes',), answer=None):
        args = ['powershell', '-NoProfile', '-ExecutionPolicy', 'Bypass', '-File',
                os.path.join(package, script + '.ps1'), '-BootRoot', self.boot,
                '-DataRoot', self.data, *extra]
        if script == 'Install':
            args += ['-BackupDir', os.path.join(self.dir, 'backup')]
        r = subprocess.run(args, capture_output=True, text=True, input=answer)
        self.output = r.stdout + r.stderr
        return r.returncode

    def unchanged(self):
        return (tree(self.boot), tree(self.data)) == self.before

    def settings(self):
        return json.loads(read(self.json).decode('utf-8'))


def check(label, ok, case=None):
    global failures
    failures += not ok
    print(('PASS ' if ok else 'FAIL ') + label, flush=True)
    if not ok and case:
        print(case.output)


READER = read(os.path.join(PACKAGE, 'files', 'BOOTX64.EFI'))

c = Case('fresh install')
check('install succeeds', c.run('Install') == 0, c)
check('reader is the startup file', read(c.loader) == READER)
check("Ventoy's file is kept as BOOTORIG.EFI", read(c.orig) == c.ventoy)
check('audio driver copied', os.path.exists(os.path.join(c.boot, 'EFI', 'BOOT', 'AUDIODXE.EFI')))
check('ventoy.json selects text mode', c.settings() == {'theme': {'display_mode': 'CLI'}})
check('ventoy.json has no byte order mark', read(c.json)[:1] == b'{')
backups = os.listdir(os.path.join(c.dir, 'backup'))
check('backup on the computer', len(backups) == 1 and read(os.path.join(
    c.dir, 'backup', backups[0], 'Ventoy-BOOTX64.EFI')) == c.ventoy)
check('installing again succeeds', c.run('Install') == 0, c)
check("BOOTORIG.EFI is still Ventoy's file, not the reader", read(c.orig) == c.ventoy)
check('uninstall succeeds', c.run('Uninstall') == 0, c)
check('both partitions are exactly as before', c.unchanged())
check('uninstall again refuses', c.run('Uninstall') == 1 and c.unchanged(), c)

OLD = ('{\r\n  "control": [ { "VTOY_DEFAULT_MENU_MODE": "1" } ],\r\n'
       '  "menu_alias": [ { "image": "/a&b.iso", "alias": "Café <test> \'x\' \\\\u0027" } ],\r\n'
       '  "auto_install": [],\r\n'
       '  "theme": { "file": "/ventoy/theme/theme.txt", "display_mode": "GUI" }\r\n}\r\n'
       ).encode('utf-8')
c = Case('existing settings', OLD)
write(os.path.join(c.data, 'ventoy', 'theme', 'theme.txt'), b'x')
c.before = (tree(c.boot), tree(c.data))
check('install succeeds', c.run('Install') == 0, c)
expected = json.loads(OLD.decode('utf-8'))
expected['theme']['display_mode'] = 'CLI'
check('only display_mode changed; other settings preserved', c.settings() == expected)
check('install again, then uninstall', c.run('Install') == 0 and c.run('Uninstall') == 0, c)
check('original ventoy.json restored byte for byte', c.unchanged())

c = Case('edited after install', b'{"theme": {"gfxmode": "800x600"}}')
c.run('Install')
edited = c.settings()
edited['control'] = [{'VTOY_DEFAULT_MENU_MODE': '1'}]
write(c.json, json.dumps(edited).encode())
check('uninstall succeeds', c.run('Uninstall') == 0, c)
check('later edits kept, display setting removed',
      c.settings() == {'theme': {'gfxmode': '800x600'},
                       'control': [{'VTOY_DEFAULT_MENU_MODE': '1'}]})

c = Case('uefi theme section', b'{"theme": {}, "theme_uefi": {"gfxmode": "max"}}')
check('install sets text mode in theme_uefi', c.run('Install') == 0 and
      c.settings() == {'theme': {}, 'theme_uefi': {'gfxmode': 'max', 'display_mode': 'CLI'}}, c)

c = Case('ventoy update')
c.run('Install')
newer = c.ventoy + b'newer ventoy'
write(c.loader, newer)  # what a Ventoy update does to the startup file
check('install after update succeeds', c.run('Install') == 0, c)
check('BOOTORIG.EFI is now the newer Ventoy file', read(c.orig) == newer)
check('uninstall restores the newer file', c.run('Uninstall') == 0 and read(c.loader) == newer, c)

for name, settings, words in (
        ('broken json', b'{"theme": ', 'not valid JSON'),
        ('missing theme file', b'{"theme": {"file": "/nope.txt"}}', 'theme file')):
    c = Case(name, settings)
    check('refuses, with the reason', c.run('Install') == 1 and words in c.output, c)
    check('nothing changed', c.unchanged())

c = Case('not a ventoy partition')
os.remove(os.path.join(c.boot, 'grub', 'grub.cfg'))
c.before = (tree(c.boot), tree(c.data))
check('refuses and changes nothing', c.run('Install') == 1 and c.unchanged(), c)

c = Case('original missing')
c.run('Install')
os.remove(c.orig)
c.before = (tree(c.boot), tree(c.data))
check('install refuses', c.run('Install') == 1 and c.unchanged(), c)
check('uninstall refuses', c.run('Uninstall') == 1 and c.unchanged(), c)

c = Case('user does not confirm')
check('anything but YES cancels and changes nothing',
      c.run('Install', extra=(), answer='yes\n') == 1 and c.unchanged(), c)
check('typing YES installs', c.run('Install', extra=(), answer='YES\n') == 0 and
      read(c.loader) == READER, c)

c = Case('damaged package')
bad = os.path.join(c.dir, 'package')
shutil.copytree(PACKAGE, bad)
write(os.path.join(bad, 'files', 'BOOTX64.EFI'), READER + b'x')
check('refuses and changes nothing', c.run('Install', package=bad) == 1 and c.unchanged(), c)

print(f'TOTAL FAILURES: {failures}')
sys.exit(1 if failures else 0)
