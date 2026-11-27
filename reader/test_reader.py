"""Builds the reader, boots it with real Ventoy in QEMU, and presses keys.

Everything happens in ordinary files under reader\\build. No physical drive is
opened, and the virtual machine has no network.
"""
import array
import os
import re
import subprocess
import sys
import threading
import time

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
sys.path.insert(0, ROOT)
import find_tools

OUT = os.path.join(HERE, 'build')
SPEECH = os.path.join(ROOT, 'uefi-speech')
LIB = os.path.join(ROOT, 'pico-src', 'pico', 'lib')
FLAGS = ['--target=x86_64-unknown-windows', '-U_WIN32', '-ffreestanding',
         '-nostdlibinc', '-fno-stack-protector', '-mno-stack-arg-probe',
         '-mno-red-zone', '-fno-builtin', '-fshort-wchar', '-Os',
         '-I' + os.path.join(SPEECH, 'include'),
         '-I' + os.path.join(ROOT, 'pico-test', 'compat'), '-I' + LIB,
         '-I' + os.path.join(ROOT, 'logger'), '-I' + HERE]


def run(*args, cwd=HERE):
    subprocess.run(args, cwd=cwd, check=True)


def run_unit_tests(clang):
    for name in ('test_speakable', 'test_message', 'test_controls'):
        unit = os.path.join(OUT, name + '.exe')
        run(clang, '-Wall', '-Wextra', '-D_CRT_SECURE_NO_WARNINGS',
            name + '.c', '-o', unit)
        run(unit)


def build(debug=True, tests=True, image=True):
    """tests: run the unit tests. image: make the virtual machine disk,
    which needs Ventoy. A release build turns both off."""
    os.makedirs(OUT, exist_ok=True)
    clang, linker = find_tools.llvm('clang'), find_tools.llvm('lld-link')
    if tests:
        run_unit_tests(clang)
    objects = []
    sources = sorted(os.path.join(LIB, n) for n in os.listdir(LIB) if n.endswith('.c'))
    sources += [os.path.join(SPEECH, 'pico_libc.c'), os.path.join(HERE, 'reader.c')]
    for source in sources:
        obj = os.path.join(OUT, os.path.basename(source)[:-2] + '.obj')
        warn = ['-w'] if source.startswith(LIB) else ['-Wall', '-Wextra']
        extra = ['-DREADER_DEBUG'] if debug else []
        run(clang, *FLAGS, *extra, *warn, '-c', source, '-o', obj)
        objects.append(obj)
    voices = os.path.join(OUT, 'voices.obj')
    run(clang, '--target=x86_64-unknown-windows', '-c', 'voices.s',
        '-o', voices, cwd=SPEECH)
    efi = os.path.join(OUT, 'reader.efi')
    run(linker, '/subsystem:efi_application', '/entry:efi_main',
        '/nodefaultlib', '/opt:ref', '/out:' + efi, *objects, voices)
    print(f'reader.efi: {os.path.getsize(efi):,} bytes', flush=True)
    if not image:
        return
    disk = os.path.join(OUT, 'reader.img')
    run(sys.executable, '-I', os.path.join(ROOT, 'logger', 'make_vm_disk.py'),
        os.path.join(ROOT, 'ventoy-release', 'extracted', 'ventoy-1.1.18'),
        disk, efi,
        'AUDIODXE.EFI=' + os.path.join(ROOT, 'opencore-release', 'extracted', 'X64',
                                       'EFI', 'OC', 'Drivers', 'AudioDxe.efi'))


def default_plan(key):
    time.sleep(30)
    key('f7', 10)
    key('down', 6)      # let a whole name play
    key('down', 0.35)   # then move again before this one can finish
    key('up', 0.35)
    key('up', 6)
    for gap in (0.03, 0.02, 0.012):  # second key during generation
        key('down', gap, hold_ms=5)
        key('down', 6, hold_ms=5)
        key('up', gap, hold_ms=5)
        key('up', 6, hold_ms=5)


def boot(plan=None, rate=44100, choose=False, sound=None, devices=()):
    """choose: press Enter on the first sound output offered. sound: QEMU
    arguments replacing the single virtual sound card. devices: extra ones."""
    log, wav = os.path.join(OUT, 'reader.log'), os.path.join(OUT, 'reader.wav')
    for path in (log, wav):
        if os.path.exists(path):
            os.remove(path)
    vm = subprocess.Popen([
        find_tools.qemu(),
        '-machine', 'q35', '-m', '1024', '-display', 'none', '-nic', 'none',
        '-drive', 'if=pflash,format=raw,readonly=on,file=' +
        find_tools.qemu_firmware(),
        '-drive', 'format=raw,snapshot=on,file=reader.img',
        *(sound or [
            '-audiodev', f'wav,id=rec,path=reader.wav,out.frequency={rate}',
            '-device', 'ich9-intel-hda', '-device', 'hda-output,audiodev=rec']),
        *devices,
        '-debugcon', 'file:reader.log', '-serial', 'file:serial.log',
        '-monitor', 'stdio',
    ], cwd=OUT, stdin=subprocess.PIPE, stdout=subprocess.DEVNULL)

    def read_log():
        if not os.path.exists(log):
            return []
        with open(log, encoding='utf-8', errors='replace') as f:
            return [line.rstrip() for line in f if line.startswith('READER:')]

    began, finished = time.time(), threading.Event()

    def stamp(text):
        print(f'{time.time() - began:7.2f}  {text}', flush=True)

    def watch():
        """Print each log line with the time this computer first saw it."""
        seen = 0
        while True:
            last = finished.is_set()
            lines = read_log()
            for line in lines[seen:]:
                stamp('    ' + re.sub(r' hash=\d+', '', line))
            seen = len(lines)
            if last:
                return
            time.sleep(0.01)

    def key(name, then_wait, hold_ms=40):
        stamp(f'key {name}')
        vm.stdin.write(f'sendkey {name} {hold_ms}\n'.encode())
        vm.stdin.flush()
        time.sleep(then_wait)

    watcher = threading.Thread(target=watch)
    watcher.start()
    try:
        if choose:  # answer the sound output question
            deadline = time.time() + 40
            while not any('offering output' in l for l in read_log()):
                assert time.time() < deadline, 'no sound output was offered'
                time.sleep(0.1)
            time.sleep(0.3)
            key('ret', 0)
        (plan or default_plan)(key)
        vm.stdin.write(b'quit\n')
        vm.stdin.flush()
        vm.wait(timeout=10)
    finally:
        finished.set()
        watcher.join()
        if vm.poll() is None:
            vm.kill()
    if os.path.exists(wav):  # QEMU leaves the WAV length fields at zero
        with open(wav, 'r+b') as f:
            size = f.seek(0, 2)
            for offset, length in ((4, size - 8), (40, size - 44)):
                f.seek(offset)
                f.write(length.to_bytes(4, 'little'))
    return read_log()


def compare_with_windows(lines):
    """Each name spoken in the VM should match a fresh Windows rendering."""
    say = os.path.join(ROOT, 'pico-test', 'build', 'pico_say.exe')
    lang = os.path.join(ROOT, 'pico-src', 'pico', 'lang')
    reference, results = os.path.join(OUT, 'windows.wav'), {}
    for line in lines:
        m = re.match(r'READER: generated samples=(\d+) hash=(\d+) text=(.*)', line)
        if not m:
            continue
        count, digest, text = int(m[1]), int(m[2]), m[3]
        subprocess.run([say, '2500000', lang, reference, text], check=True,
                       stdout=subprocess.DEVNULL)
        with open(reference, 'rb') as f:
            pcm = array.array('H', f.read()[44:])
        h = 2166136261
        for v in pcm:
            h = ((h ^ v) * 16777619) & 0xFFFFFFFF
        results.setdefault(text, []).append((count, len(pcm), digest == h))
    print('--- comparison with Windows (UEFI samples, Windows samples, identical)')
    for text, found in results.items():
        print(f'    {text!r}: {sorted(set(found))}')


if __name__ == '__main__':
    build()
    compare_with_windows(boot())
