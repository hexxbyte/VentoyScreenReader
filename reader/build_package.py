"""Builds the release reader (no debug port output) and assembles the package.

Output: dist\\ventoy-screen-reader-0.1-test\\ and the matching .zip file.
"""
import hashlib
import os
import shutil
import zipfile

import test_reader as reader

ROOT = reader.ROOT
NAME = 'ventoy-screen-reader-0.1-test'
DIST = os.path.join(ROOT, 'dist')
OUT = os.path.join(DIST, NAME)
SRC = os.path.join(ROOT, 'package-src')


def copy(source, *target):
    path = os.path.join(OUT, *target)
    os.makedirs(os.path.dirname(path), exist_ok=True)
    shutil.copyfile(source, path)


def main():
    reader.build(debug=False)
    efi = os.path.join(reader.OUT, 'reader.efi')
    with open(efi, 'rb') as f:
        binary = f.read()
    assert b'VENTOY-SCREEN-READER-STUB' in binary, 'installer marker missing'

    if os.path.isdir(OUT):
        shutil.rmtree(OUT)
    copy(efi, 'files', 'BOOTX64.EFI')
    copy(os.path.join(ROOT, 'opencore-release', 'extracted', 'X64', 'EFI', 'OC',
                      'Drivers', 'AudioDxe.efi'), 'files', 'AUDIODXE.EFI')
    for name in ('Install.ps1', 'Uninstall.ps1', 'Common.ps1', 'README.txt'):
        with open(os.path.join(SRC, name), encoding='utf-8') as f:
            text = f.read()
        text.encode('ascii')  # Windows PowerShell 5.1 and Notepad safe
        with open(os.path.join(OUT, name), 'w', encoding='ascii', newline='\r\n') as f:
            f.write(text)
    for script in ('Install', 'Uninstall'):
        with open(os.path.join(OUT, script + '.cmd'), 'w', newline='\r\n') as f:
            f.write('@echo off\n'
                    'powershell -NoProfile -ExecutionPolicy Bypass -File '
                    f'"%~dp0{script}.ps1"\n'
                    'echo.\npause\n')
    copy(os.path.join(SRC, 'LICENSE.txt'), 'LICENSE.txt')
    copy(os.path.join(SRC, 'LICENSE.txt'), 'source', 'LICENSE.txt')
    copy(os.path.join(ROOT, 'pico-src', 'pico', 'lib', 'NOTICE'),
         'LICENSES', 'SVOX-Pico-NOTICE.txt')
    copy(os.path.join(ROOT, 'pico-src', 'pico_resources', 'NOTICE'),
         'LICENSES', 'SVOX-Pico-voice-NOTICE.txt')
    copy(os.path.join(ROOT, 'opencore-release', 'LICENSE.txt'),
         'LICENSES', 'OpenCorePkg-LICENSE.txt')
    copy(os.path.join(ROOT, 'opencore-release', 'EDK2-License.txt'),
         'LICENSES', 'EDK2-License.txt')
    # Our own code, in the same folder layout the build scripts expect.
    for folder, names in {
        'reader': ['reader.c', 'controls.h', 'message.h', 'speakable.h',
                   'test_controls.c', 'test_message.c', 'test_speakable.c',
                   'test_reader.py', 'test_long.py', 'test_menus.py', 'test_boot.py',
                   'test_textmode.py', 'test_controls_vm.py', 'test_release.py',
                   'test_installer.py', 'pico_sequence.c', 'compare.py',
                   'build_package.py', 'ventoy.json'],
        'logger': ['highlight.h', 'make_vm_disk.py'],
        'uefi-speech': ['pico_libc.c', 'voices.s'],
        'pico-test': ['compat/endian.h'],
        'package-src': ['Common.ps1', 'Install.ps1', 'Uninstall.ps1', 'README.txt',
                        'LICENSE.txt'],
    }.items():
        for name in names:
            copy(os.path.join(ROOT, folder, name), 'source', folder, name)
    for name in ('find_tools.py', 'find_tools.ps1'):
        copy(os.path.join(ROOT, name), 'source', name)
    include = os.path.join(ROOT, 'uefi-speech', 'include')
    for name in os.listdir(include):
        copy(os.path.join(include, name), 'source', 'uefi-speech', 'include', name)
    with open(os.path.join(OUT, 'source', 'BUILDING.txt'), 'w', newline='\r\n') as f:
        f.write('Needs LLVM (clang, lld-link) and Python 3 on Windows.\n'
                'Place the picotts source, at the commit named in README.txt, in\n'
                'pico-src next to these folders. reader/build_package.py also\n'
                'expects the files from OpenCorePkg 1.0.8 in opencore-release\n'
                'and the NOTICE files from picotts. test_reader.py holds the\n'
                'compiler commands.\n')

    sums = []
    for name in ('files/BOOTX64.EFI', 'files/AUDIODXE.EFI', 'Install.ps1',
                 'Uninstall.ps1', 'Common.ps1'):
        with open(os.path.join(OUT, name), 'rb') as f:
            sums.append(f'{hashlib.sha256(f.read()).hexdigest().upper()}  {name}')
    with open(os.path.join(OUT, 'SHA256SUMS'), 'w', newline='\r\n') as f:
        f.write('\n'.join(sums) + '\n')

    archive = os.path.join(DIST, NAME + '.zip')
    with zipfile.ZipFile(archive, 'w', zipfile.ZIP_DEFLATED) as z:
        for base, _, names in os.walk(OUT):
            for name in names:
                path = os.path.join(base, name)
                z.write(path, os.path.relpath(path, DIST))
    with open(archive, 'rb') as f:
        digest = hashlib.sha256(f.read()).hexdigest()
    print(f'{archive}: {os.path.getsize(archive):,} bytes, sha256 {digest}')


if __name__ == '__main__':
    main()
