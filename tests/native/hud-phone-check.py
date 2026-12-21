"""Compare the three device passes to the independent desktop gesture replay."""
from pathlib import Path
import hashlib
import re
import sys


def require(ok, reason):
    if not ok:
        raise ValueError(reason)


def audit(scene, trace, reference):
    oil = scene == 'oil'
    packets = 16 if oil else 39
    frames = 4040 if oil else 3450
    contacts = 16 if oil else 42
    edits = [3960, 3980] if oil else [3320, 3325, 3360, 3380]
    expected = re.findall(r'^HUD_INPUT (\d+) ([\da-f]+) ([\da-f]+)$', reference, re.M)
    require(len(expected) == packets and
            [int(t) for t, raw, sent in expected if raw != sent] == edits, 'reference')
    lines = [line for line in trace.splitlines() if line.startswith(('RD_', 'PASS HUD'))]
    require(len(lines) == 3*(packets+2)+1 and lines[-1].startswith('PASS HUD off/on/off,'), 'incomplete')
    for i in range(3):
        start = i*(packets+2)
        for j, (t, raw, sent) in enumerate(expected):
            row = lines[start+j].split()
            require(row[:5] == ['RD_TOUCH', t, raw if i == 1 else sent, sent, sent], 'gesture')
        head, sep, tail = lines[start+packets].partition(' PASS GLES2 ')
        require(sep and head.startswith(f'RD_HUD {scene} pass={i} '), 'pass order')
        info = dict(pair.split('=') for pair in head.split()[2:])
        counters = tail.partition(' color_bins=')[0]
        status = lines[start+packets+1]
        require(counters.startswith(f'frames={frames} ') and f' touches={contacts} ' in counters,
                'frame or contact count')
        prefix = 'save=5 reads=5' if oil else 'save=0 reads=2'
        require(status.startswith(f'RD_STATUS {prefix} writes=0 recovered=false audio=0 ') and
                re.search(r'decoded=[1-9]\d* plays=[1-9]\d* pcm=[1-9]\d* missing=0 errors=0$', status),
                'save or audio')
        require(info['leaks'] == '0' and re.fullmatch('[0-9a-f]{16}', info['hash']), 'pixel bounds')
        if i == 0:
            baseline = counters, status
            original = info['hash']
        require((counters, status) == baseline, 'engine or mixer changed')
        if i == 1:
            require(int(info['mapped']) == len(edits) and info['resumes'] == '1' and
                    int(info['fire' if oil else 'stick']) > 0 and int(info['atlas']) > 0 and
                    info['hashes'] == '1/3', 'mapping or recognition')
            require(int(info['changed']) >= 1000 and info['hash'] != original, 'no visible change')
        else:
            require(all(info[key] == '0' for key in
                        ('mapped', 'stick', 'fire', 'atlas', 'changed', 'resumes')) and
                    info['hashes'] == '0/0' and info['hash'] == original, 'rollback')


def main(folder, desktop):
    mode, archive, apk = (folder/'mode.txt').read_text().split()
    require(mode in ('hud-oil-short', 'hud-prison-short') and
            re.fullmatch('cache-lab-[a-f0-9]{32}', archive), 'candidate')
    work = folder.parent/archive
    for name, digest in [('runner.apk', apk.lower()),
                         ('lib/arm64-v8a/libretro_cpu.so', hashlib.sha256((folder/'libretro_cpu.so').read_bytes()).hexdigest())]:
        require(hashlib.sha256((work/name).read_bytes()).hexdigest() == digest, 'candidate mismatch')
    scene = mode.split('-')[1]
    reference = (desktop/f'gesture-{scene}-layout.log').read_text()
    trace = (folder/'live.log').read_text()
    audit(scene, trace, reference)
    mutations = [('RD_TOUCH 155 ', 'RD_TOUCH 156 '), ('pass=1', 'pass=2'), ('resumes=1', 'resumes=0'),
                 ('leaks=0', 'leaks=1'), ('writes=0', 'writes=1'), ('errors=0', 'errors=1'),
                 ('hashes=1/3', 'hashes=0/3'), (' calls=', ' calls=9'), ('PASS HUD', 'STOP HUD')]
    for before, after in mutations:
        try:
            audit(scene, trace.replace(before, after, 1), reference)
        except ValueError:
            continue
        raise RuntimeError(f'accepted corrupt {before}')
    print(f'PASS {scene} device packets match desktop, off/on/off and {len(mutations)} negative checks')


if __name__ == '__main__':
    main(Path(sys.argv[1]), Path(sys.argv[2]))
