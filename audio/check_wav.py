"""Reports each audible stretch in a 16-bit WAV file and its pitch."""
import array
import struct
import sys

# QEMU may leave the two length fields at zero, so read the header directly.
with open(sys.argv[1], 'rb') as f:
    data = f.read()
assert data[:4] == b'RIFF' and data[36:40] == b'data', 'unexpected WAV layout'
channels, rate = struct.unpack_from('<HI', data, 22)
assert struct.unpack_from('<H', data, 34)[0] == 16
pcm = array.array('h', data[44:len(data) - (len(data) - 44) % (2 * channels)])
left = pcm[::channels]
print(f'{rate} Hz, {channels} channels, {len(left) / rate:.2f} s')

block = rate // 100  # 10 ms
loud = [max(map(abs, left[i:i + block])) > 100
        for i in range(0, len(left), block)] + [False]
start, found = None, 0
for i, on in enumerate(loud):
    if on and start is None:
        start = i
    elif not on and start is not None:
        part = left[start * block:i * block]
        rising = sum(a < 0 <= b for a, b in zip(part, part[1:]))
        seconds = len(part) / rate
        print(f'sound at {start / 100:.2f} s for {seconds:.2f} s, '
              f'about {rising / seconds:.0f} Hz, peak {max(map(abs, part))}')
        start, found = None, found + 1
if not found:
    print('recording is silent')
