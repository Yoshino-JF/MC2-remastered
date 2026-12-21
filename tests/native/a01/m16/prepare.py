"""Read existing A01 occupancy and decode the locally supplied PVRTC for the desktop study."""
import json
import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[4]
sys.path[:0] = [str(ROOT/'out/MC2-Texture-Pilot-v1'), str(ROOT/'out/texture-pilot-tools')]
import work
import texture2ddecoder

def prepare(qa):
    db = json.loads((ROOT/'out/a01-uv/atlas.json').read_bytes())
    work.require(db['atlas']=='8f7bc4e3c3923cfd' and db['size']==1024, 'A01 mismatch')
    masks = [bytearray(1024**2) for _ in range(3)]
    for record in db['records']:
        slot = 1 if record['family'] != 'm16' else 0
        for part in record['parts']:
            spans = part['spans']
            for a,b in zip(spans[::2], spans[1::2], strict=True):
                masks[slot][a:b]=b'\1'*(b-a)
                if record['path']=='weapons/m16/m16_reflex.bdae' and record['mesh']=='l1_m16':
                    masks[2][a:b]=b'\1'*(b-a)
    overlap=sum(x & y for x,y in zip(*masks[:2]))
    work.require(overlap==202 and sum(masks[0])==152443 and sum(masks[2])==78942, 'Unexpected coverage')
    qa.mkdir(exist_ok=True,parents=True)
    (qa/'coverage.bin').write_bytes(b''.join(masks))
    raw=work.source(ROOT/'input/mc2-105.zip',work.TASKS['A01'])
    bits=struct.unpack_from('<I',raw,24)[0]
    sys.stdout.buffer.write(texture2ddecoder.decode_pvrtc(raw[52:52+1024*1024*bits//8],1024,1024,bits==2))

if __name__=='__main__':
    prepare(Path(sys.argv[1]))
