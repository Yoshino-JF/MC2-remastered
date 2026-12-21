"""Verify independent, fresh Android CPU sessions. These are not in-level reloads."""
import re
import sys
from statistics import mean
from pathlib import Path


def require(condition, reason):
    if not condition:
        raise ValueError(reason)


def session(folder, reuse):
    label = 'font-reuse' if reuse else 'font-control'
    require((folder/'mode.txt').read_text().split()[0] == label, 'unexpected mode')
    text = (folder/'live.log').read_text()
    require('GLYPH_FAIL' not in text and 'GLYPH_RANGE' not in text, 'bad glyph data')
    rows = re.findall(r'^RD_CANDIDATE pass=(\d) PASS GLES2 (.+)$', text, re.M)
    times = re.findall(r'^RD_FONT_TIMES f1508=(\d+)$', text, re.M)
    require([r[0] for r in rows] == ['0','1'] and len(times) == 2, 'incomplete phone runs')
    require(rows[0][1] == rows[1][1], 'independent sessions diverged')
    fields = dict(re.findall(r'(\w+)=(\S+)', rows[0][1]))
    require(fields['frames'] == '2375' and fields['touches'] == '6' and fields['read'] == '67462634',
            'incomplete prison load')
    require(fields['save'] == '2' and fields['reads'] == '5' and fields['writes'] == '0', 'unexpected save')
    require(fields['missing'] == fields['errors'] == '0' and int(fields['plays']) >= 8, 'audio')
    require(int(fields['draws']) > 40000 and int(fields['color_bins']) >= 32, 'empty scene')
    if reuse:
        markers = re.findall(r'^RD_GLYPH_(BEGIN|RELEASE) (.+)$', text, re.M)
        require([m[0] for m in markers] == ['BEGIN','RELEASE']*2, 'bad session boundaries')
        require(all(m[1] == 'entries=0' for m in markers[::2]), 'cache leaked into fresh session')
        require(markers[1] == markers[3], 'cache counters differ between runs')
        counts = dict(re.findall(r'(\w+)=(\d+)', markers[1][1]))
        require(0 < int(counts['entries']) <= min(2048, int(counts['requests'])), 'empty or oversized cache')
        require(0 <= int(counts['hits']) < int(counts['requests']), 'invalid hits')
        print('Fresh-session counters:', markers[1][1])
    else:
        require('RD_GLYPH_' not in text, 'instrumented control')
    print(label, 'f1508 us', *times, 'ticks', fields['ticks'])
    return fields, [int(t) for t in times]


def audit(control, trial, *reverse):
    a, control_us = session(control, False)
    b, trial_us = session(trial, True)
    if reverse:
        require(len(reverse)==2 and len({d.resolve() for d in (control,trial,*reverse)})==4, 'expected four distinct ABBA folders')
        for initial, repeat in zip((trial,control), reverse):
            for item in ('mode.txt', 'libretro_cpu.so', 'run'):
                require((initial/item).read_bytes()==(repeat/item).read_bytes(), 'binary changed during ABBA')
        b2, bt = session(reverse[0], True)
        a2, at = session(reverse[1], False)
        require(a == a2 and b == b2, 'different results in the reverse run')
        control_us.extend(at)
        trial_us.extend(bt)
    ticks_a, ticks_b = int(a.pop('ticks')), int(b.pop('ticks'))
    require(a == b, 'output, save or audio mismatch')
    print('PASS', len(control_us), 'fresh sessions each, same final hash and counters, hash', a['hash'],
          'tick difference', ticks_a-ticks_b)
    print('Frame 1508 mean ms, control %.2f, reuse %.2f' % (mean(control_us)/1000,mean(trial_us)/1000))


if __name__ == '__main__':
    audit(*(Path(arg) for arg in sys.argv[1:]))

