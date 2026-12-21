"""Check an isolated Android control/fast replay log. Never accepts a partial run."""
import re
import sys
from pathlib import Path


def require(ok, message):
    if not ok:
        raise ValueError(message)


def check(log):
    lines = log.splitlines()
    reports = [dict(re.findall(r'(\w+)=(\S+)', s)) for s in lines if 'RD_LOAD CHECK ' in s]
    require([r.get('fast') for r in reports] == ['false', 'true'], 'expected one complete pair')
    a, b = reports
    for r in reports:
        require(all(r.get(k) == '1650' for k in ('records', 'f', 'ref')), 'incomplete frame trace')
        require(r['writes'] == '0' and int(r['save']) > 0, 'unexpected save state')
        require(r['diff'] == r['stateDiff'] == '0', 'frame-level divergence')
        require(r['errors'] == r['missing'] == '0', 'audio error')
        require(int(r['heavy']) >= 2, 'level load missing')
        require(re.fullmatch('[a-f0-9]{8}/[a-f0-9]{8}', r['saves']) and '2144df1c' not in r['saves'],
                'invalid save digest or CRC residue')
    for k in ('init', 'end', 'saves', 'save', 'reads', 'plays', 'decoded', 'pcm', 'heavy'):
        require(a[k] == b[k], f'{k} mismatch')
    require(int(a['hits']) == 0 and int(b['peak']) > 500000 and int(b['hits']) > 1000000,
            'compare path not exercised')
    require(not any(' old=' in s for s in lines), 'different frame data')
    require(sum('RD_PAIR_END STOP GLES2 frames=1650' in s and 'touches=6' in s and
                f"ticks={b['end']}" in s for s in lines) == 1, 'missing end marker')
    print(f"PASS paired 1650 frames ticks={b['end']} fast={b['hits']} saves={b['saves']} audio={b['plays']}")
    # Identify the comparable load bursts by workload, independent of frame index.
    rows = [dict(re.findall(r'(\w+)=(\d+)', s)) for s in lines if 'RD_LOAD f=' in s and 'cmpFast=' in s]
    for lo, hi in [(21000000, 22000000), (90000000, 96000000)]:
        pair = [r for r in rows if lo <= int(r['ticks']) < hi and int(r['cmpSlow']) + int(r['cmpFast']) > 500000]
        require(len(pair) == 2, f'missing load pair in {lo}..{hi}')
        left, right = pair
        require(left['f'] == right['f'] and left['ticks'] == right['ticks'], 'load phase mismatch')
        require(left['cmpFast'] == '0' and int(left['cmpSlow']) == int(right['cmpFast']) + int(right['cmpSlow']),
                'compare calls changed')
        print(f"PASS frame {left['f']} ticks={left['ticks']} us={left['total']}->{right['total']} "
              f"exits={left['exits']}->{right['exits']}")


if __name__ == '__main__':
    check(Path(sys.argv[1]).read_text(encoding='utf-8-sig'))
