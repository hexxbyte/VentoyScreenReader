"""Boots Pico speech in QEMU, records it, and compares it with the Windows build."""
import array
import glob
import os
import shutil
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
sys.path.insert(0, ROOT)
import find_tools

OUT = os.path.join(HERE, 'build')
ESP = os.path.join(OUT, 'esp')
LIB = os.path.join(ROOT, 'pico-src', 'pico', 'lib')
PHRASE = 'Ubuntu 24.04 desktop, A M D 64.'  # must match say_test.c
FLAGS = ['--target=x86_64-unknown-windows', '-U_WIN32', '-ffreestanding',
         '-nostdlibinc', '-fno-stack-protector', '-mno-stack-arg-probe',
         '-mno-red-zone', '-fno-builtin', '-Os', '-Iinclude',
         '-I../pico-test/compat', '-I../pico-src/pico/lib']


def run(*args):
    subprocess.run(args, cwd=HERE, check=True)


os.makedirs(os.path.join(ESP, 'EFI', 'BOOT'), exist_ok=True)
objects = []
sources = sorted(glob.glob(os.path.join(LIB, '*.c'))) + ['pico_libc.c', 'say_test.c']
for source in sources:
    obj = 'build/' + os.path.splitext(os.path.basename(source))[0] + '.obj'
    quiet = ['-w'] if source.startswith(LIB) else ['-Wall', '-Wextra']
    run(find_tools.llvm('clang'), *FLAGS, *quiet, '-c', source, '-o', obj)
    objects.append(obj)
run(find_tools.llvm('clang'), '--target=x86_64-unknown-windows', '-c', 'voices.s',
    '-o', 'build/voices.obj')
efi = os.path.join(ESP, 'EFI', 'BOOT', 'BOOTX64.EFI')
run(find_tools.llvm('lld-link'), '/subsystem:efi_application', '/entry:efi_main', '/nodefaultlib',
    '/opt:ref', '/out:' + efi, *objects, 'build/voices.obj')
print(f'UEFI program: {os.path.getsize(efi):,} bytes')
shutil.copy(os.path.join(ROOT, 'opencore-release', 'extracted', 'X64', 'EFI',
                         'OC', 'Drivers', 'AudioDxe.efi'), ESP)

log, wav = os.path.join(OUT, 'speech.log'), os.path.join(OUT, 'speech.wav')
for path in (log, wav):
    if os.path.exists(path):
        os.remove(path)
vm = subprocess.Popen([
    find_tools.qemu(),
    '-machine', 'q35', '-m', '256', '-display', 'none', '-nic', 'none',
    '-drive', 'if=pflash,format=raw,readonly=on,file=' +
    find_tools.qemu_firmware(),
    '-drive', 'format=raw,file=fat:rw:esp',
    '-audiodev', 'wav,id=rec,path=speech.wav',
    '-device', 'ich9-intel-hda', '-device', 'hda-output,audiodev=rec',
    '-debugcon', 'file:speech.log', '-monitor', 'stdio',
], cwd=OUT, stdin=subprocess.PIPE, stdout=subprocess.DEVNULL)
text = ''
started = time.time()
try:
    while time.time() - started < 120 and vm.poll() is None:
        time.sleep(0.5)
        if os.path.exists(log):
            with open(log, errors='replace') as f:
                text = f.read()
            if 'SPEECH: done' in text:
                break
    time.sleep(1)
    vm.stdin.write(b'quit\n')
    vm.stdin.flush()
    vm.wait(timeout=10)
finally:
    if vm.poll() is None:
        vm.kill()

lines = text.splitlines()
for line in lines:
    if line.startswith(('SPEECH', 'FAIL')):
        print(line)
dump = ''.join(l[2:] for l in lines if l.startswith('P:'))
if not dump:
    sys.exit('no speech samples came out of the virtual machine')
uefi = array.array('h', [int(dump[i:i + 4], 16) - (0x10000 if dump[i] >= '8' else 0)
                         for i in range(0, len(dump), 4)])

reference = os.path.join(OUT, 'windows.wav')
subprocess.run([os.path.join(ROOT, 'pico-test', 'build', 'pico_say.exe'), '2500000',
                os.path.join(ROOT, 'pico-src', 'pico', 'lang'), reference, PHRASE],
               check=True)
with open(reference, 'rb') as f:
    windows = array.array('h', f.read()[44:])
print(f'samples: UEFI {len(uefi)}, Windows {len(windows)}')
if len(uefi) == len(windows):
    diffs = [abs(a - b) for a, b in zip(uefi, windows)]
    print(f'samples that differ: {sum(d > 0 for d in diffs)}, '
          f'largest difference: {max(diffs)}')
# QEMU leaves the WAV length fields at zero; fill them in so players can open it.
with open(wav, 'r+b') as f:
    size = f.seek(0, 2)
    for offset, length in ((4, size - 8), (40, size - 44)):
        f.seek(offset)
        f.write(length.to_bytes(4, 'little'))
print('virtual sound card recording:')
sys.stdout.flush()
subprocess.run([sys.executable, '-I', os.path.join(ROOT, 'audio', 'check_wav.py'), wav])
