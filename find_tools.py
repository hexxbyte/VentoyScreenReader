"""Finds LLVM and QEMU, so neither one has to be on PATH.

Each program is looked for in this order:
  1. the folder named by the LLVM_DIR or QEMU_DIR environment variable
     (the program's folder, or the folder above a "bin" folder)
  2. PATH
  3. the usual install folders

If LLVM_DIR or QEMU_DIR is set but wrong, that is an error: another copy is not
silently used instead.
"""
import os
import shutil


def _install_roots():
    roots = [os.environ.get(name) for name in
             ('ProgramFiles', 'ProgramW6432', 'ProgramFiles(x86)')]
    local = os.environ.get('LOCALAPPDATA')
    if local:
        roots.append(os.path.join(local, 'Programs'))
    return [root for root in roots if root]


def _find(program, variable, usual):
    name = program + '.exe'
    chosen = os.environ.get(variable, '').strip().strip('"')
    if chosen:
        for folder in (chosen, os.path.join(chosen, 'bin')):
            path = os.path.join(folder, name)
            if os.path.isfile(path):
                return os.path.abspath(path)
        raise SystemExit(f'{variable} is set to "{chosen}", but {name} is not there.')
    found = shutil.which(name)
    if found:
        return os.path.abspath(found)
    for root in _install_roots():
        path = os.path.join(root, usual, name)
        if os.path.isfile(path):
            return path
    raise SystemExit(f'Could not find {name}. Install it, or set {variable} '
                     'to the folder that contains it.')


def llvm(program):
    """Full path of an LLVM program, such as 'clang' or 'lld-link'."""
    return _find(program, 'LLVM_DIR', os.path.join('LLVM', 'bin'))


def qemu():
    """Full path of the 64-bit PC emulator."""
    return _find('qemu-system-x86_64', 'QEMU_DIR', 'qemu')


def qemu_firmware():
    """Full path of the UEFI firmware file that comes with QEMU."""
    folder = os.path.dirname(qemu())
    for parts in (('share',), ('..', 'share', 'qemu')):
        path = os.path.normpath(os.path.join(folder, *parts, 'edk2-x86_64-code.fd'))
        if os.path.isfile(path):
            return path
    raise SystemExit(f'QEMU was found in "{folder}", but its UEFI firmware file '
                     'edk2-x86_64-code.fd was not. Set QEMU_DIR to a full QEMU '
                     'install folder.')
