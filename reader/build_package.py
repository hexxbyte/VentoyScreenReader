"""Builds the release reader (no debug port output) and assembles the package.
No tests are run. Run build.cmd in the top folder to also get the downloads.

Output: dist\\ventoy-screen-reader-0.1-test\\ and the matching .zip file.
"""
import hashlib
import os
import shutil
import subprocess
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


def find_pandoc():
    """pandoc.exe from a folder on PATH, or None. Unlike shutil.which, this
    does not also look in the current folder."""
    for folder in os.environ.get('PATH', '').split(os.pathsep):
        folder = folder.strip().strip('"')
        if os.path.isabs(folder):
            path = os.path.join(folder, 'pandoc.exe')
            if os.path.isfile(path):
                return path
    return None


def add_manual():
    """The manual goes in the release as HTML if pandoc is on PATH, and
    otherwise as the Markdown file."""
    source = os.path.join(ROOT, 'doc', 'readme.md')
    pandoc = find_pandoc()
    if not pandoc:
        copy(source, 'readme.md')
        print('pandoc was not found on PATH. The manual is readme.md.')
        return
    # pagetitle names the page without adding a second visible heading.
    subprocess.run([pandoc, source, '--from=markdown', '--to=html5', '--standalone',
                    '--metadata', 'pagetitle=Ventoy Screen Reader: User Manual',
                    '--metadata', 'lang=en-US',
                    '--output', os.path.join(OUT, 'readme.html')], check=True)
    print(f'The manual is readme.html, made with {pandoc}')


def write_windows_text(text, name):
    text.encode('ascii')  # Windows PowerShell 5.1 and Notepad safe
    with open(os.path.join(OUT, name), 'w', encoding='ascii', newline='\r\n') as f:
        f.write(text)


def main():
    reader.build(debug=False, tests=False, image=False)
    efi = os.path.join(reader.OUT, 'reader.efi')
    with open(efi, 'rb') as f:
        binary = f.read()
    assert b'VENTOY-SCREEN-READER-STUB' in binary, 'installer marker missing'

    if os.path.isdir(OUT):
        shutil.rmtree(OUT)
    copy(efi, 'files', 'BOOTX64.EFI')
    copy(os.path.join(ROOT, 'opencore-release', 'extracted', 'X64', 'EFI', 'OC',
                      'Drivers', 'AudioDxe.efi'), 'files', 'AUDIODXE.EFI')
    for name in ('Install.ps1', 'Uninstall.ps1', 'Common.ps1'):
        with open(os.path.join(SRC, name), encoding='utf-8') as f:
            write_windows_text(f.read(), name)
    add_manual()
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
        'package-src': ['Common.ps1', 'Install.ps1', 'Uninstall.ps1', 'LICENSE.txt'],
    }.items():
        for name in names:
            copy(os.path.join(ROOT, folder, name), 'source', folder, name)
    for name in ('README.md', 'build.cmd', 'build.ps1',
                 'find_tools.py', 'find_tools.ps1'):
        copy(os.path.join(ROOT, name), 'source', name)
    copy(os.path.join(ROOT, 'doc', 'readme.md'), 'source', 'doc', 'readme.md')
    include = os.path.join(ROOT, 'uefi-speech', 'include')
    for name in os.listdir(include):
        copy(os.path.join(include, name), 'source', 'uefi-speech', 'include', name)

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
