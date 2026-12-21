"""Project the connected thumb/palm surface, keeping sleeve and other fingers protected."""
import io
import struct
import sys
import zipfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
import atlas

with zipfile.ZipFile(atlas.ROOT/'input/mc2-105.zip') as game:
    with zipfile.ZipFile(io.BytesIO(game.read('GloftBPHP/data/3d.pak'))) as pak:
        raw=pak.read('characters/US/references/marine/fp/marine_chief_fp.bdae')
if raw[:2]==b'PK':
    with zipfile.ZipFile(io.BytesIO(raw)) as model:
        raw=model.read('little_endian_not_quantized.bdae')
u=lambda off: atlas.u(raw,off)
i=59020
atlas.require(u(i)==828 and u(i-164)==225 and u(i-124)==32 and u(i-72)==24,'unexpected glove layout')
indices=raw[u(i+4):u(i+4)+2*828]
atlas.require(atlas.fnv(indices)=='b04367b367308e01','unexpected arm index stream')
idx=struct.unpack('<828H',indices)
uv=[struct.unpack_from('<ff',raw,u(i-88)+32*j+24) for j in idx]
_,bones=atlas.labels(raw,i,225)
triangles=[set(uv[k:k+3]) for k in range(0,828,3)]
thumb={uv[k] for k,j in enumerate(idx) if any(node.endswith('Finger02') for node in bones[j])}
atlas.require(thumb,'missing thumb')
while True:
    expanded=thumb.union(*(tri for tri in triangles if thumb & tri))
    if expanded==thumb:
        break
    thumb=expanded
groups=['hand' if tri <= thumb else 'other' for tri in triangles]
atlas.require(groups.count('hand')==92,'unexpected palm shell')
_,masks=atlas.raster(uv,groups,0)
mask=(masks['hand'] & ~masks['other']).to_bytes(1024*1024,'little')
atlas.require(100000<mask.count(1)<400000,'hand coverage')
Path(sys.argv[1]).write_bytes(mask)
print('PASS palm 92 triangles, protected 184, exclusive coverage', mask.count(1))

if len(sys.argv)==3:
    # Use the connected forearm shell. Exclude the small detached upper arm
    # triangle and any texels shared with the palm or individual fingers.
    sleeve=triangles[2]
    while True:
        expanded=sleeve.union(*(t for t in triangles if t & sleeve))
        if expanded==sleeve:
            break
        sleeve=expanded
    groups=['sleeve' if t<=sleeve else 'other' for t in triangles]
    atlas.require(groups.count('sleeve')==79 and not sleeve & thumb,'unexpected cuff')
    _,layers=atlas.raster(uv,groups,0)
    cloth=layers['sleeve'] & ~layers['other']
    atlas.require(not (cloth & masks['hand']) and cloth,'overlapping sleeve')
    Path(sys.argv[2]).write_bytes(cloth.to_bytes(1024*1024,'little'))
    print('PASS forearm 79 triangles, protected 197, exclusive coverage',cloth.bit_count())
