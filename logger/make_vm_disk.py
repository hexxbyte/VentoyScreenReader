"""Builds a Ventoy test disk as an ordinary file. Never opens a physical drive.

usage: make_vm_disk.py RELEASE_DIR OUTPUT.img [LOGGER.efi]

Layout (MBR, like a default Ventoy install): a FAT32 data partition holding
blank placeholder .iso files, then the 32 MB VTOYEFI partition.
"""
import lzma
import os
import struct
import sys

SECTOR = 512
PART1_START = 2048
PART1_SECTORS = 96 * 2048
EFI_SECTORS = 32 * 2048
ISO_NAMES = ('ALPHA', 'BRAVO', 'CHARLIE')
ISO_BYTES = 1024 * 1024


def entry(name11, attr, cluster, size):
    e = bytearray(32)
    e[:11] = name11
    e[11] = attr
    struct.pack_into('<H', e, 20, cluster >> 16)
    struct.pack_into('<HI', e, 26, cluster & 0xFFFF, size)
    struct.pack_into('<H', e, 24, 0x5D7B)  # a valid FAT date
    return bytes(e)


def long_entries(name, short11):
    """VFAT long-name entries, in on-disk order, for one 8.3 alias."""
    check = 0
    for b in short11:
        check = ((check >> 1) + ((check & 1) << 7) + b) & 0xFF
    units = [ord(c) for c in name]
    if len(units) % 13:
        units.append(0)
        units += [0xFFFF] * (-len(units) % 13)
    out = []
    count = len(units) // 13
    for n in range(count, 0, -1):
        part = struct.pack('<13H', *units[(n - 1) * 13:n * 13])
        e = bytearray(32)
        e[0] = n | (0x40 if n == count else 0)
        e[1:11], e[11], e[13] = part[:10], 0x0F, check
        e[14:26], e[28:32] = part[10:22], part[22:]
        out.append(bytes(e))
    return b''.join(out)


ROOT_CLUSTERS = 8


def make_fat32(total):
    """FAT32 volume, one sector per cluster, files in the root directory."""
    reserved, nfats = 32, 2
    fatsz = (total * 4 + SECTOR - 1) // SECTOR
    clusters = total - reserved - nfats * fatsz
    assert clusters >= 65525
    vol = bytearray(total * SECTOR)

    boot = bytearray(SECTOR)
    boot[:11] = b'\xeb\x58\x90MSWIN4.1'
    struct.pack_into('<HBHBHHBHHHII', boot, 11, SECTOR, 1, reserved, nfats,
                     0, 0, 0xF8, 0, 63, 255, PART1_START, total)
    struct.pack_into('<IHHIHH', boot, 36, fatsz, 0, 0, 2, 1, 6)
    boot[64], boot[66] = 0x80, 0x29
    struct.pack_into('<I', boot, 67, 0x1234ABCD)
    boot[71:90] = b'VENTOY     FAT32   '
    boot[510:512] = b'\x55\xaa'
    info = bytearray(SECTOR)
    struct.pack_into('<I', info, 0, 0x41615252)
    struct.pack_into('<III', info, 484, 0x61417272, 0xFFFFFFFF, 0xFFFFFFFF)
    info[510:512] = b'\x55\xaa'
    for base in (0, 6):
        vol[base * SECTOR:(base + 1) * SECTOR] = boot
        vol[(base + 1) * SECTOR:(base + 2) * SECTOR] = info

    # The root directory is a chain of clusters starting at cluster 2.
    fat = [0x0FFFFFF8, 0x0FFFFFFF, *range(3, 2 + ROOT_CLUSTERS), 0x0FFFFFFF]
    root = entry(b'VENTOY     ', 0x08, 0, 0)
    long_names = [n for n in os.environ.get('VM_ISO_NAMES', '').split(';') if n]
    for index, name in enumerate(long_names or ISO_NAMES):
        first, count = len(fat), ISO_BYTES // SECTOR
        fat += range(first + 1, first + count)
        fat.append(0x0FFFFFFF)
        if long_names:  # full file names, including the extension
            alias = f'TEST~{index + 1}'.ljust(8).encode() + b'ISO'
            root += long_entries(name, alias)
        else:
            alias = name.ljust(8).encode() + b'ISO'
        root += entry(alias, 0x20, first, ISO_BYTES)
    real_data = {}
    real = os.environ.get('VM_REAL_ISO')
    if real:  # a real image, listed under its own file name
        with open(real, 'rb') as f:
            content = f.read()
        first, count = len(fat), (len(content) + SECTOR - 1) // SECTOR
        assert first + count + 16 < clusters, 'image too large for test disk'
        fat += range(first + 1, first + count)
        fat.append(0x0FFFFFFF)
        alias = b'REAL~1  ISO'
        root += long_entries(os.path.basename(real), alias)
        root += entry(alias, 0x20, first, len(content))
        real_data = {first: content}
    folder = None
    settings = os.environ.get('VM_VENTOY_JSON')
    if settings:  # entoyentoy.json; Ventoy requires lowercase names
        with open(settings, 'rb') as f:
            content = f.read()
        assert 0 < len(content) <= SECTOR
        folder_cluster, file_cluster = len(fat), len(fat) + 1
        fat += [0x0FFFFFFF, 0x0FFFFFFF]
        listing = (entry(b'.          ', 0x10, folder_cluster, 0) +
                   entry(b'..         ', 0x10, 0, 0) +
                   long_entries('ventoy.json', b'VENTOY~1JSO') +
                   entry(b'VENTOY~1JSO', 0x20, file_cluster, len(content)))
        root += (long_entries('ventoy', b'VENTOY~1   ') +
                 entry(b'VENTOY~1   ', 0x10, folder_cluster, 0))
        folder = {folder_cluster: listing, file_cluster: content}
    packed = struct.pack(f'<{len(fat)}I', *fat)
    for i in range(nfats):
        off = (reserved + i * fatsz) * SECTOR
        vol[off:off + len(packed)] = packed
    data = (reserved + nfats * fatsz) * SECTOR
    assert len(root) <= ROOT_CLUSTERS * SECTOR, 'too many test files'
    vol[data:data + len(root)] = root
    for cluster, content in {**(folder or {}), **real_data}.items():
        start = data + (cluster - 2) * SECTOR
        vol[start:start + len(content)] = content
    return vol


class Fat16:
    """Just enough FAT16 editing to put the logger in \\EFI\\BOOT."""

    def __init__(self, image):
        self.d = image
        (self.bps, self.spc, self.reserved, self.nfats,
         roots, total16) = struct.unpack_from('<HBHBHH', image, 11)
        self.fatsz = struct.unpack_from('<H', image, 22)[0]
        total = total16 or struct.unpack_from('<I', image, 32)[0]
        self.root = (self.reserved + self.nfats * self.fatsz) * self.bps
        self.root_len = roots * 32
        self.data = self.root + (self.root_len + self.bps - 1) // self.bps * self.bps
        self.csize = self.spc * self.bps
        self.clusters = (total * self.bps - self.data) // self.csize
        assert self.clusters >= 4085, 'not FAT16'

    def get(self, c):
        return struct.unpack_from('<H', self.d, self.reserved * self.bps + c * 2)[0]

    def put(self, c, v):
        for i in range(self.nfats):
            off = (self.reserved + i * self.fatsz) * self.bps + c * 2
            struct.pack_into('<H', self.d, off, v)

    def offset(self, c):
        return self.data + (c - 2) * self.csize

    def slots(self, cluster):
        """Offsets of every 32-byte slot in a directory (0 = root)."""
        if cluster == 0:
            yield from range(self.root, self.root + self.root_len, 32)
            return
        while 2 <= cluster < 0xFFF8:
            start = self.offset(cluster)
            yield from range(start, start + self.csize, 32)
            cluster = self.get(cluster)

    def find(self, directory, name11):
        for off in self.slots(directory):
            if self.d[off] == 0:
                break
            if self.d[off + 11] != 0x0F and self.d[off:off + 11] == name11:
                return off
        raise SystemExit(f'{name11!r} not found in the Ventoy image')

    def rename(self, directory, old, new):
        long_slots = []
        target = self.find(directory, old)
        for off in self.slots(directory):
            if off == target:
                break
            if self.d[off + 11] == 0x0F and self.d[off] != 0xE5:
                long_slots.append(off)
            else:
                long_slots = []
        for off in long_slots:  # drop the old long name
            self.d[off] = 0xE5
        self.d[target:target + 11] = new
        self.d[target + 12] = 0

    def add(self, directory, name11, content):
        need = max(1, (len(content) + self.csize - 1) // self.csize)
        free = [c for c in range(2, self.clusters + 2) if self.get(c) == 0][:need]
        if len(free) < need:
            raise SystemExit('not enough free space in VTOYEFI')
        for i, c in enumerate(free):
            self.put(c, free[i + 1] if i + 1 < need else 0xFFFF)
            chunk = content[i * self.csize:(i + 1) * self.csize]
            self.d[self.offset(c):self.offset(c) + self.csize] = \
                chunk.ljust(self.csize, b'\0')
        for off in self.slots(directory):
            if self.d[off] in (0, 0xE5):
                self.d[off:off + 32] = entry(name11, 0x20, free[0], len(content))
                return
        raise SystemExit('no free directory slot')


def partition(boot, start, count, ptype):
    return struct.pack('<B3sB3sII', boot, b'\xfe\xff\xff', ptype,
                       b'\xfe\xff\xff', start, count)


def main():
    release, output = sys.argv[1], sys.argv[2]

    def read(*parts):
        with open(os.path.join(release, *parts), 'rb') as f:
            return f.read()

    efi = bytearray(lzma.decompress(read('ventoy', 'ventoy.disk.img.xz')))
    assert len(efi) == EFI_SECTORS * SECTOR
    if len(sys.argv) > 3:
        fs = Fat16(efi)
        d = struct.unpack_from('<H', efi, fs.find(0, b'EFI        ') + 26)[0]
        d = struct.unpack_from('<H', efi, fs.find(d, b'BOOT       ') + 26)[0]
        fs.rename(d, b'BOOTX64 EFI', b'BOOTORIGEFI')
        with open(sys.argv[3], 'rb') as f:
            fs.add(d, b'BOOTX64 EFI', f.read())
        for extra in sys.argv[4:]:  # NAME.EXT=path, added to \EFI\BOOT
            name, path = extra.split('=', 1)
            stem, _, ext = name.upper().partition('.')
            assert len(stem) <= 8 and len(ext) <= 3, 'use an 8.3 name'
            with open(path, 'rb') as f:
                fs.add(d, (stem.ljust(8) + ext.ljust(3)).encode(), f.read())

    part2 = PART1_START + PART1_SECTORS
    disk = bytearray((part2 + EFI_SECTORS) * SECTOR)
    mbr = bytearray(read('boot', 'boot.img'))
    mbr[0x180:0x190] = bytes(range(0x10, 0x20))  # test disk identifier
    mbr[0x1B8:0x1BC] = b'VTST'
    mbr[446:510] = (partition(0x80, PART1_START, PART1_SECTORS, 0x07) +
                    partition(0, part2, EFI_SECTORS, 0xEF)).ljust(64, b'\0')
    mbr[510:512] = b'\x55\xaa'
    disk[:SECTOR] = mbr
    core = lzma.decompress(read('boot', 'core.img.xz'))
    assert len(core) <= (PART1_START - 1) * SECTOR
    disk[SECTOR:SECTOR + len(core)] = core
    disk[PART1_START * SECTOR:part2 * SECTOR] = make_fat32(PART1_SECTORS)
    disk[part2 * SECTOR:] = efi

    # 'xb' refuses to overwrite anything; remove a stale test image first.
    if os.path.isfile(output):
        os.remove(output)
    if not output.lower().endswith('.img'):
        raise SystemExit('output must be an .img file')
    with open(output, 'xb') as f:
        f.write(disk)
    print(f'wrote {output} ({len(disk)} bytes)')


main()
