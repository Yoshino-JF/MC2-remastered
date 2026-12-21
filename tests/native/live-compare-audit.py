"""Audit paired real-time phone runs. Clock-driven events need not share frame IDs."""
import re
import sys
from pathlib import Path


def require(condition, reason):
    if not condition:
        raise ValueError(reason)


def audit(log):
    samples, summaries, reports, pace = [], [], [], []
    for line in log.splitlines():
        fields = dict(re.findall(r'\b(\w+)=(\S+)', line))
        if 'RD_LOAD CHECK ' in line:
            summaries.append((fields, samples))
            samples = []
        elif 'RD_LOAD f=' in line and 'cmpFast=' in line:
            samples.append({k: int(fields[k]) for k in ('ticks', 'cmpFast', 'cmpSlow', 'exits', 'total', 'f')})
        elif 'RD_OFFSCREEN pass=' in line or 'RD_PAIR_END ' in line:
            require('PASS GLES2' in line or 'STOP GLES2' in line, line)
            reports.append(fields)
        elif 'RD_PACE ' in line:
            pace.append(fields)
    require(len(summaries) == 2 and not samples, 'need exactly two complete sessions')
    require(len(reports) == (2 if pace else 1), 'missing terminal report')
    if pace:
        require([s['pass'] for s in pace] == ['0', '1'], 'incomplete pbuffer runs')
        require([s['pass'] for s in reports] == ['0', '1'], 'disordered readbacks')
        require(all(int(s['color_bins']) >= 32 for s in reports), 'empty readback')
        require(all(int(s['n']) == 120 for s in pace), 'incomplete timing samples')
    totals = []
    for i, (row, measurements) in enumerate(summaries):
        require(row['fast'] == ('true' if i else 'false'), 'wrong pass order')
        require(row['fixed'] == 'false' and int(row['elapsedMs']) >= 39000, 'not live 60 Hz clock')
        require(row['f'] == row['records'] == row['ref'] == '2375' and row['touches'] == '6', 'incomplete input')
        require(row['writes'] == '0' and int(row['save']) > 0 and int(row['reads']) > 0, 'unexpected save access')
        require(re.fullmatch('[a-f0-9]{8}/[a-f0-9]{8}', row['saves']) and '2144df1c' not in row['saves'], 'invalid profile checksum')
        require(len(set(row['saves'].split('/'))) == 1, 'profile changed during playback')
        require(row['audio'] == '1' and int(row['sinkFrames']) > 48000 and int(row['pcm']) > 0, 'native output inactive')
        require(0 <= int(row['busyFrames']) < int(row['sinkFrames']), 'invalid callback statistics')
        require(row['errors'] == row['missing'] == '0' and int(row['plays']) > 0, 'audio error')
        require(int(row['hits']) > 1000000 if i else int(row['hits']) == 0, 'compare path not exercised')
        bursts = []
        for lo, hi in [(21000000, 22000000), (90000000, 96000000)]:
            found = [s for s in measurements if lo <= s['ticks'] < hi and s['cmpFast'] + s['cmpSlow'] > 500000]
            require(len(found) == 1, f'expected one loading burst {lo}..{hi}')
            require(found[0]['cmpFast'] > 500000 if i else found[0]['cmpFast'] == 0, 'wrong compare path in burst')
            bursts.append(found[0])
        require(bursts[0]['f'] + 1 == bursts[1]['f'], 'disjoint load phases')
        require(any(180000000 <= s['ticks'] < 195000000 and s['f'] > 1500 for s in measurements), 'missing checkpoint transition')
        if i or pace:
            end = reports[i if pace else 0]
            require(end['ticks'] == row['end'] and end['frames'] == '2375' and end['touches'] == '6', 'bad end marker')
            require(int(end['draws']) > 25000 and int(end['read']) > 65000000, 'scene not loaded')
        totals.append((sum(s['total'] for s in bursts), sum(s['exits'] for s in bursts)))
    a, b = [s[0] for s in summaries]
    for key in ['init', 'save', 'saves']:
        require(a[key] == b[key], f'{key} changed across paired sessions')
    if pace:
        # Offscreen sessions always use the two pinned desktop slots. An APK
        # session may start at another checkpoint and has no readback.
        for row, report in zip((a, b), reports):
            require(row['saves'] == '06431a80/06431a80', 'wrong test profile')
            require(int(report['draws']) > 40000 and int(row['plays']) > 6, 'loading screen only')
        for key in ['reads', 'decoded', 'plays']:
            require(a[key] == b[key], f'{key} changed across paired sessions')
    require(totals[1][1] < totals[0][1] // 4, 'too many bridge exits')
    for i, (row, _) in enumerate(summaries):
        print(f"PASS fast={row['fast']} durationMs={row['elapsedMs']} loadUs={totals[i][0]} exits={totals[i][1]} "
              f"plays={row['plays']} busyFrames={row['busyFrames']}/{row['sinkFrames']}")
    if pace:
        print('Pbuffer last 120 frames P95 us', *[s['p95us'] for s in pace])
    print('Load change %.1f%%' % (100 * (totals[1][0] / totals[0][0] - 1)))


if __name__ == '__main__':
    audit(Path(sys.argv[1]).read_text(encoding='utf-8-sig'))
