"""Check the pinned runtime import plan and prove the allowed CJK interval."""
import hashlib
import struct
from pathlib import Path


def require(condition, reason):
    if not condition:
        raise ValueError(reason)


def check_plan(folder):
    # The Java importer checks the digest on both first import and warm opens.
    # Ensure its generated digest, the JS import and the native ranges agree.
    hashes = {
        'PreviewPlan.java': '07ca138c2486f8e218ca0e5359554a63f538664fed04440f2b2b3211a5f4afc3',
        'ranges.js': '9ae0f1dc187f8eb7b816014fb425807156c288dad930a5b9e1830f7fbf0e5bf4',
        'ranges.tsv': '925e1f432d30b7af1f13e5adb79785abb296f9595f907856c6827cf7911799bb',
    }
    for name, expected in hashes.items():
        require(hashlib.sha256((folder/name).read_bytes()).hexdigest() == expected, 'changed plan ' + name)
    rows = [line.split('\t') for line in (folder/'ranges.tsv').read_text('utf8').splitlines()]
    matches = [r for r in rows if r[1] == '14125020']
    require(matches == [['GloftBPHP/data/2d/fonts/wqyzenhei.ttf', '14125020', '0', '14125020', '17085002']],
            'ambiguous callback stream')
    with (folder/'sample.bin').open('rb') as f:
        f.seek(int(matches[0][4]))
        data = f.read(int(matches[0][3]))
    require(hashlib.sha256(data).hexdigest() == 'e4cd3a7b5abcc2d0f5c870c0f1b4a0e8fcbe7e570b856f944b4ac92cff908f85',
            'font identity')
    # Only parse the known hash-pinned sfnt. The guest selects Windows UCS-4.
    tables = [struct.unpack_from('>4sIII', data, 12+i*16) for i in range(struct.unpack_from('>H', data, 4)[0])]
    cmap, = [offset for tag, _, offset, size in tables if tag == b'cmap']
    count = struct.unpack_from('>H', data, cmap+2)[0]
    sub = [struct.unpack_from('>HHI', data, cmap+4+8*i) for i in range(count)]
    pos, = [cmap+offset for platform, encoding, offset in sub if (platform, encoding) == (3, 10)]
    require(struct.unpack_from('>H', data, pos)[0] == 12, 'unexpected cmap format')
    groups = struct.unpack_from('>I', data, pos+12)[0]
    mapped = set()
    for i in range(groups):
        lo, hi, base = struct.unpack_from('>III', data, pos+16+i*12)
        mapped.update(c for c in range(max(lo, 0x4e00), min(hi+1, 0xa000)) if base+c-lo)
    require(mapped == set(range(0x4e00, 0x9fbc)), 'font coverage changed')
    print('PASS unique pinned stream, importer and cmap U+4E00..U+9FBB, 20924 mapped, 68 excluded')


if __name__ == '__main__':
    check_plan(Path('out/rd-preview'))

