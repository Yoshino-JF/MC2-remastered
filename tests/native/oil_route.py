"""Shared desktop oil-rig replay helpers. Touch input only."""
import re
import zlib


def check_journal(source, result, seed, writes):
    """Check the four-slot rotation and CRCs in native/preview/profile.rs."""
    changed = set()
    for i in range(4):
        name = f'slot{i}'
        before, after = (source / name).read_bytes(), (result / name).read_bytes()
        for data, generation in ((before, seed), (after, seed + writes)):
            seq = generation - (generation - i) % 4
            if (not data.startswith(b'RDMC2105\x01' + seq.to_bytes(8, 'little'))
                    or zlib.crc32(data[:-4]).to_bytes(4, 'little') != data[-4:]):
                raise ValueError(f'{name} generation or checksum mismatch')
        if before != after:
            changed.add(i)
    if changed != {(seed + step + 1) % 4 for step in range(writes)}:
        raise ValueError(f'unexpected slot changes: {changed}')


def turn(frame, dx, dy, n):
    # Initial contact, two ticks per move. Round ties towards positive infinity.
    return [(frame+2*i, 1, 2 if i==0 else 1 if i==n else 3,
             510+(2*dx*i+n)//(2*n), 220+(2*dy*i+n)//(2*n)) for i in range(n+1)]


def encode(route):
    start=1510  # The last automatic menu contact ends at 1506.
    stream=[]
    held=set()
    for end,events in route:
        if end<=start:
            raise ValueError('non-increasing route')
        seen=set()
        for f,slot,a,x,y in sorted(events):
            if not (start<=f<end and (f,slot) not in seen and 0<=x<800 and 0<=y<480
                    and slot in (0,1) and a in (1,2,3) and (slot in held)==(a!=2)):
                raise ValueError(f'bad route at {f}/{slot}')
            seen.add((f,slot))
            if a==1:
                held.remove(slot)
            else:
                held.add(slot)
            stream.append(f'{f},{slot},{a},{x},{y};')
        start=end
    if held:
        raise ValueError('incomplete input route')
    return ''.join(stream)


def check_contacts(log, route):
    raw=[]
    for f,packet in re.findall(r'^PAD (\d+) .* raw=([a-f0-9]+) sent=',log,re.M):
        if int(f)<1510:
            continue
        for slot in (0,1):
            ev=int(packet,16)>>(32*slot)&0xffffffff
            if ev:
                raw.append(f'{f},{slot},{ev>>20},{ev>>10&1023},{ev&1023};')
    if ''.join(raw)!=encode(route):
        raise ValueError('wrong physical contact trace')
    return len(raw)

