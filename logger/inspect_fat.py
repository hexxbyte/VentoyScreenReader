"""Read-only listing of a FAT12/16 image (optionally .xz compressed)."""
import lzma
import struct
import sys

data = open(sys.argv[1], 'rb').read()
if sys.argv[1].endswith('.xz'):
    data = lzma.decompress(data)

bps, spc, reserved, nfats, root_entries, total16 = struct.unpack_from('<HBHBHH', data, 11)
fatsz = struct.unpack_from('<H', data, 22)[0]
total = total16 or struct.unpack_from('<I', data, 32)[0]
root = (reserved + nfats * fatsz) * bps
first_data = root + (root_entries * 32 + bps - 1) // bps * bps
clusters = (total * bps - first_data) // (spc * bps)
fat16 = clusters >= 4085


def next_cluster(c):
    base = reserved * bps
    if fat16:
        return struct.unpack_from('<H', data, base + c * 2)[0]
    v = struct.unpack_from('<H', data, base + c * 3 // 2)[0]
    return v >> 4 if c & 1 else v & 0xFFF


def chain(c):
    seen = set()
    while 2 <= c < clusters + 2 and c not in seen:
        seen.add(c)
        start = first_data + (c - 2) * spc * bps
        yield data[start:start + spc * bps]
        c = next_cluster(c)


def walk(directory, prefix):
    long_name = []
    for off in range(0, len(directory), 32):
        e = directory[off:off + 32]
        if e[0] == 0:
            break
        if e[0] == 0xE5:
            long_name = []
            continue
        if e[11] == 0x0F:
            long_name.insert(0, (e[1:11] + e[14:26] + e[28:32]).decode('utf-16le'))
            continue
        short = e[:8].decode('latin1').rstrip()
        ext = e[8:11].decode('latin1').rstrip()
        name = ''.join(long_name).split('\0')[0] or short + ('.' + ext if ext else '')
        long_name = []
        if name in ('.', '..') or e[11] & 8:
            continue
        cluster, size = struct.unpack_from('<HI', e, 26)
        if e[11] & 16:
            print(f'{"<dir>":>10}  {prefix}{name}/')
            walk(b''.join(chain(cluster)), prefix + name + '/')
        else:
            print(f'{size:>10}  {prefix}{name}')


free = sum(next_cluster(c) == 0 for c in range(2, clusters + 2))
print(f'{"FAT16" if fat16 else "FAT12"}, {total * bps} bytes, free {free * spc * bps} bytes')
walk(data[root:root + root_entries * 32], '/')
