"""List the largest files in a ZIP and copy its DLLs to a folder (flat names)."""
import lzma, os, sys, zipfile
with zipfile.ZipFile(sys.argv[1]) as z:
    items = sorted(z.infolist(), key=lambda i: -i.file_size)
    for i in items[:8]:
        print(f'{i.file_size:>12,}  {i.filename}')
    for i in items:
        if i.filename.lower().endswith('.dll'):
            data = z.read(i)
            with open(os.path.join(sys.argv[2], os.path.basename(i.filename)), 'xb') as f:
                f.write(data)
            print(f'{os.path.basename(i.filename)}: {len(data):,} bytes, '
                  f'{len(lzma.compress(data, preset=9)):,} xz-compressed')
