"""Boots a disk image in QEMU without a window, sends keys, takes screenshots.

usage: run_vm.py IMAGE.img OUTDIR STEP...
A STEP is  wait:SECONDS  key:NAME  shot:NAME  or  type:TEXT (then Enter)
The image is opened with snapshot=on, so the guest cannot change it.
"""
import os
import struct
import subprocess
import sys
import time
import zlib

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import find_tools


def ppm_to_png(src, dst):
    with open(src, 'rb') as f:
        assert f.readline().strip() == b'P6'
        w, h = map(int, f.readline().split())
        f.readline()
        rgb = f.read()
    rows = b''.join(b'\0' + rgb[y * w * 3:(y + 1) * w * 3] for y in range(h))

    def chunk(kind, body):
        return (struct.pack('>I', len(body)) + kind + body +
                struct.pack('>I', zlib.crc32(kind + body)))

    with open(dst, 'wb') as f:
        f.write(b'\x89PNG\r\n\x1a\n' +
                chunk(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 2, 0, 0, 0)) +
                chunk(b'IDAT', zlib.compress(rows)) + chunk(b'IEND', b''))


def main():
    image, outdir, steps = sys.argv[1], sys.argv[2], sys.argv[3:]
    os.makedirs(outdir, exist_ok=True)
    image = os.path.relpath(image, outdir).replace('\\', '/')
    vm = subprocess.Popen([
        find_tools.qemu(),
        '-machine', 'q35', '-m', '1024', '-display', 'none', '-nic', 'none',
        '-drive', 'if=pflash,format=raw,readonly=on,file=' +
        find_tools.qemu_firmware(),
        '-drive', f'format=raw,snapshot=on,file={image}',
        '-debugcon', 'file:menu.log', '-serial', 'file:serial.log',
        '-monitor', 'stdio',
    ], cwd=outdir, stdin=subprocess.PIPE, stdout=subprocess.DEVNULL)

    def monitor(command):
        vm.stdin.write((command + '\n').encode())
        vm.stdin.flush()

    try:
        for step in steps:
            action, value = step.split(':', 1)
            if action == 'wait':
                time.sleep(float(value))
            elif action == 'key':
                monitor('sendkey ' + value)
                time.sleep(1.5)
            elif action == 'type':
                names = {' ': 'spc', '-': 'minus', '/': 'slash', '>': 'shift-dot',
                         '.': 'dot'}
                for c in value:
                    if c.isupper():
                        c = 'shift-' + c.lower()
                    monitor('sendkey ' + names.get(c, c) + ' 30')
                    time.sleep(0.15)
                monitor('sendkey ret')
                time.sleep(1.5)
            elif action == 'shot':
                monitor(f'screendump {value}.ppm')
                time.sleep(2)
                ppm = os.path.join(outdir, value + '.ppm')
                ppm_to_png(ppm, os.path.join(outdir, value + '.png'))
                os.remove(ppm)
            else:
                raise SystemExit('unknown step ' + step)
        monitor('quit')
        vm.wait(timeout=10)
    finally:
        if vm.poll() is None:
            vm.kill()

    log = os.path.join(outdir, 'menu.log')
    with open(log, encoding='utf-8', errors='replace') as f:
        for line in f:
            if any(k in line for k in ('LOGGER', 'HIGHLIGHT', 'ERROR:')):
                print(line.rstrip())


main()
