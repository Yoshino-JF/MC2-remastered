"""Read-only A01 atlas diagnostic for the local MC2 1.0.5 data and desktop traces."""
import argparse
import io
import json
import math
import re
import struct
import zipfile
from collections import defaultdict
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
SIZE = 1024
ATLAS = '8f7bc4e3c3923cfd'
SIGHT = [1, 640, 56, 83]


def require(ok, message):
    if not ok:
        raise ValueError(message)


def u(b, pos):
    return struct.unpack_from('<I', b, pos)[0]


def string(b, offset):
    return b[offset:offset+128].split(b'\0')[0].decode('ascii', 'replace')


def references(b, pointer):
    return [m.start() for m in re.finditer(re.escape(struct.pack('<I', pointer)), b[:u(b, 40)])
            if m.start() % 4 == 0]


def fnv(buf):
    h = 14695981039346656037
    for byte in buf:
        h = ((h ^ byte) * 1099511628211) & 0xffffffffffffffff
    return f'{h:016x}'


def labels(b, i, count):
    # Link mesh -> skin -> bone IDs -> named nodes. A single node can own several parts.
    rec, = references(b, i-168)
    mesh = string(b, u(b, rec-12))
    skin = b.find((mesh + '-skin\0').encode())
    require(skin >= 0, mesh)
    desc, = references(b, skin)
    k = u(b, desc+4)
    require(string(b, u(b, k+112)) == '#' + mesh, mesh)
    bones = []
    for t in range(u(b, k+116)):
        bone = u(b, u(b, k+120)+4*t)
        node, = [string(b, u(b, x-8)) for x in references(b, bone)
                 if string(b, u(b, x-8)).endswith('-node')]
        bones.append(node.removesuffix('-node'))
    weights = u(b, k+144)
    require(1 <= weights <= 4 and u(b, k+124) == count*(1+weights), mesh)
    groups = []
    for j in range(count):
        pos = u(b, k+128) + j*4*(1+weights)
        values = struct.unpack_from(f'<{weights}f', b, pos+4)
        require(min(values) >= 0 and abs(sum(values)-1) < .00001, mesh)
        groups.append({bones[b[pos+t]] for t, v in enumerate(values) if v > 0})
    return mesh.removesuffix('-mesh'), groups


def models(source):
    with zipfile.ZipFile(source) as game:
        data = game.read('GloftBPHP/data/3d.pak')
    with zipfile.ZipFile(io.BytesIO(data)) as pak:
        for path in sorted(pak.namelist()):
            if not path.endswith('.bdae'):
                continue
            b = pak.read(path)
            if b[:2] == b'PK':
                with zipfile.ZipFile(io.BytesIO(b)) as model:
                    b = model.read('little_endian_not_quantized.bdae')
            if b'weapon_atlas_01.tga\0' not in b.lower():
                continue
            require(b[:4] == b'BRES' and u(b, 12) == len(b) and
                    0 < u(b, 36) < u(b, 40) < len(b), path)
            yield path, b


def meshes(path, b):
    start = u(b, 40)
    for i in range(u(b, 36)+32, start-8, 4):
        if u(b, i-20) != 0xffff0100 or string(b, u(b, i-28)) != 'weapons_01':
            continue
        n, ix, count, vb = u(b, i), u(b, i+4), u(b, i-164), u(b, i-88)
        require(0 < n == u(b, i-24)*3 and u(b, i-160) == i-124 and
                u(b, i-124) == 32 and u(b, i-72) == 24 and u(b, i-48) == 2 and
                start <= ix <= len(b)-2*n and start <= vb <= len(b)-32*count, path)
        idx = struct.unpack_from(f'<{n}H', b, ix)
        require(min(idx) == u(b, i-8) == 0 and max(idx) == u(b, i-4) < count, path)
        name, parts = labels(b, i, count)
        uv = [struct.unpack_from('<ff', b, vb+32*j+24) for j in idx]
        require(all(math.isfinite(x) and -1 < x < 2 for pt in uv for x in pt), path)
        nodes = [' + '.join(sorted(set.union(*(parts[j] for j in idx[k:k+3]))))
                 for k in range(0, n, 3)]
        yield name, count, idx, uv, nodes


def first(x):
    return max(0, min(SIZE, math.ceil(x-.5)))


def edge(p, q, y):
    return p[0] + (q[0]-p[0])*((y-p[1])/(q[1]-p[1]))


def raster(uv, nodes, dx):
    # Match DrawStudy::cover. Round the translated U to the precision of the replay buffer.
    def move(x):
        return struct.unpack('<f', struct.pack('<f', x+dx/SIZE))[0] * SIZE
    coords = [(move(x), y*SIZE) for x, y in uv]
    parts = defaultdict(lambda: bytearray(SIZE*SIZE))
    for k, node in enumerate(nodes):
        buf = parts[node]
        a, b, c = sorted(coords[k*3:k*3+3], key=lambda pt: pt[1])
        for row in range(first(a[1]), first(c[1])):
            y = row+.5
            left = edge(a, c, y)
            right = edge(a, b, y) if y < b[1] else edge(b, c, y)
            x0, x1 = sorted((first(left), first(right)))
            buf[row*SIZE+x0:row*SIZE+x1] = b'\1'*(x1-x0)
    bounds = [f(axis) for f in (min, max) for axis in zip(*coords)]
    return bounds, {node: int.from_bytes(buf, 'little') for node, buf in parts.items()}


def union(masks):
    out = 0
    for mask in masks:
        out |= mask
    return out


def spans(bits):
    buf = bits.to_bytes(SIZE*SIZE, 'little')
    return [v for m in re.finditer(b'\1+', buf) for v in m.span()]


def rect(x, y, w, h):
    require(0 <= x < x+w <= SIZE and 0 <= y < y+h <= SIZE, 'rectangle outside atlas')
    buf = bytearray(SIZE*SIZE)
    for row in range(y, y+h):
        buf[row*SIZE+x:row*SIZE+x+w] = b'\1'*w
    return int.from_bytes(buf, 'little')


def observations(traces):
    by_index = defaultdict(list)
    for folder in traces:
        for scene, length in [('prison', 2560), ('oilrig', 4320)]:
            lines = (folder / (scene+'.log')).read_text().splitlines()
            end, = [int(l.split()[2].split('=')[1]) for l in lines if l.startswith('PASS GLES2 frames=')]
            hz = end * 60 // length
            require(hz in (60, 90) and length*hz == 60*end, scene)
            found = 0
            for line in lines:
                if not line.startswith('DRAW ') or 'Sampler0=1024x1024/'+ATLAS not in line:
                    continue
                fields = dict(re.findall(r'(\w+)=([^ ]+)', line))
                bounds = fields['uvbuf'].split('[')[1].rstrip(']').split(',')
                key = int(fields['n']), fields['uvRelative']
                by_index[key].append(dict(scene=scene, hz=hz, frame=int(line.split()[1]),
                    draw=int(line.split()[2]), base=int(fields['uvBase']), mask=fields['uvMask'],
                    texels=int(fields['uvTexels']), bounds=[float(v)*SIZE for v in bounds]))
                found += 1
            require(found, f'{scene} missing A01')
    return by_index


def batches(idx, count, events):
    for batch in (1, 2):
        n = len(idx)*batch
        if not any(length == n for length, _ in events):
            continue
        for order in ([(0,)] if batch == 1 else [(0, 1), (1, 0)]):
            data = struct.pack(f'<{n}H', *(v+offset*count for offset in order for v in idx))
            key = n, fnv(data)
            for event in events.get(key, []):
                yield event, order


def analyze(source, traces):
    events = observations(traces)
    records, masks, seen = [], [], set()
    for path, b in models(source):
        family = path.split('/')[1].removeprefix('pickup_')
        before = len(records)
        for name, count, idx, uv, nodes in meshes(path, b):
            variants = {0: []}
            left = min(x for x, _ in uv)*SIZE
            for ev, order in batches(idx, count, events):
                dx = round(ev['bounds'][0]-left)
                variants.setdefault(dx, []).append((ev, order))
            for dx, hits in variants.items():
                bounds, parts = raster(uv, nodes, dx)
                bits = union(parts.values())
                rec = dict(path=path, family=family, mesh=name, n=len(idx), dx=dx,
                           bounds=[round(x, 3) for x in bounds], texels=bits.bit_count(),
                           clipped=min(bounds)<0 or max(bounds)>SIZE, events=[], parts=[])
                if hits:
                    actual = fnv(bits.to_bytes(SIZE*SIZE, 'little'))
                    for ev, order in hits:
                        # The log prints UV bounds with five significant digits.
                        require(max(abs(v-w) for v, w in zip(bounds, ev['bounds'])) < .06 and
                                ev['mask'] == actual and ev['texels'] == rec['texels'],
                                f"{path} {dx} {actual} {rec['texels']} vs {ev}")
                        require(id(ev) not in seen, 'ambiguous runtime match')
                        seen.add(id(ev))
                        rec['events'].append(dict(ev, batch=list(order)))
                records.append(rec)
                masks.append(bits)
                for node, part in sorted(parts.items()):
                    rec['parts'].append(dict(node=node, texels=part.bit_count(), spans=spans(part)))
        require(len(records) > before, path)
    require(len(seen) == sum(map(len, events.values())), 'unmatched A01 draw')
    full = union(masks)
    families = {f: union(m for r, m in zip(records, masks) if r['family'] == f)
                for f in sorted({r['family'] for r in records})}
    overlaps = {f: {g: (m & n).bit_count() for g, n in families.items()} for f, m in families.items()}
    target = rect(*SIGHT)
    for r, m in zip(records, masks):
        r['sight'] = (target & m).bit_count()
    return dict(atlas=ATLAS, size=SIZE, models=len({r['path'] for r in records}),
                meshes=sum(r['dx']==0 for r in records), draws=len(seen), texels=full.bit_count(),
                overlaps=overlaps, sight=SIGHT, records=records)


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('--source', type=Path, default=ROOT/'input/mc2-105.zip')
    ap.add_argument('--trace', type=Path, required=True, nargs='+')
    ap.add_argument('--out', type=Path, default=ROOT/'out/a01-uv')
    args = ap.parse_args()
    report = analyze(args.source, args.trace)
    payload = json.dumps(report, ensure_ascii=False, separators=(',', ':'))
    template = (HERE/'viewer.html').read_text(encoding='utf-8')
    require(template.count('/*PAYLOAD*/') == 1, 'missing report slot')
    args.out.mkdir(exist_ok=True, parents=True)
    (args.out/'atlas.json').write_text(payload, encoding='utf-8')
    (args.out/'index.html').write_text(template.replace('/*PAYLOAD*/', payload.replace('<', r'\u003c')),
                                      encoding='utf-8')
    print({k: v for k, v in report.items() if k != 'records'})
    for r in report['records']:
        if r['events']:
            print(r['path'], r['mesh'], r['dx'], r['texels'], 'draws', len(r['events']), 'sight', r['sight'])


if __name__ == '__main__':
    main()
