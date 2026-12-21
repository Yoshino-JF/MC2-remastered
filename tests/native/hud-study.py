"""Isolated desktop tactile probes. No user files or APK changes."""
import os
from pathlib import Path
import re
import shutil
import subprocess

ROOT = Path(__file__).resolve().parents[2]
# Coordinates on the transport grid. End with the sight to avoid changing
# the weapon mode during the other tests.
GROUPS = {
    'row': [(734,395), (660,395), (680,395), (690,395), (700,395), (770,395), (790,395)],
    'edge': [(734,395), (734,315), (734,335), (734,345), (734,450), (772,454), (772,462)],
}
START, PERIOD = 3960, 36
# Fire decisions in group order from the unmodified guest. Same 800x480
# transport coordinates, different logical widths and heights.
EXPECTED = {
    '853x480': ('1001111', '1011100'),
    '1024x471': ('1000110', '1011100'),
    '1024x461': ('1000110', '1011110'),
}


def require(ok, message):
    if not ok:
        raise RuntimeError(message)


ATLAS = '3f93fd13d50c77f6'
FIRE = '22,598,162,734'
DOWN = '24,748,164,884'
SIGHT = '132,1048,218,1136'
STICK = ('176,824,400,1048','1870,2,2046,176','1898,182,2028,312')


def boxes(text, frame, logical):
    found = {}
    for line in text.splitlines():
        if not line.startswith(f'HUD_BOX {frame} '):
            continue
        _, _, batch, extent, atlas, xy, uv = line.split()
        if atlas != ATLAS or uv[3:] not in (FIRE, DOWN, SIGHT, *STICK):
            continue
        require(extent == logical, f'unexpected logical size {extent}')
        key = uv[3:]
        require(key not in found, f'ambiguous control {frame} {key}')
        found[key] = (batch, tuple(map(float, xy[3:].split(','))))
    return found


def check_batches(folder, logical):
    prison = (folder/'drop-baseline-direct.log').read_text(errors='replace')
    oil = (folder/'oil-baseline-direct.log').read_text(errors='replace')
    require('DRAW 390 ' in prison and not boxes(prison, 390, logical), 'menu false positive')
    stick = boxes(prison, 3384, logical)
    require(set(stick) == set(STICK) and len({v[0] for v in stick.values()}) == 1,
            'expected three stick layers in a single draw')
    base, outer, inner = [stick[k][1] for k in STICK]
    require(base[0] < outer[0] < inner[0] and inner[2] < outer[2] < base[2] and
            outer[1] < inner[1] < base[1], 'unexpected stick deflection')
    for frame in (3950,3970,4185,4395):
        oil_ui = boxes(oil, frame, logical)
        fire = DOWN if frame == 3970 else FIRE
        require(set(oil_ui) == {fire,SIGHT} and oil_ui[fire][0] == oil_ui[SIGHT][0],
                f'fire and sight batch mismatch at {frame}')
        x0,y0,x1,y1 = oil_ui[fire][1]
        sx,sy,ex,ey = oil_ui[SIGHT][1]
        require(x0 < sx < x1 < ex and y0 < sy < y1 < ey, 'expected overlapping controls')
    print(f'PASS {logical} menu excluded, moving stick grouped, fire press/release and sight verified')


def run(folder, size, group, layout=False):
    original = GROUPS[group]
    # Synthetic finger taps on the enlarged, inset controls. Integer grid
    # rounding is independent of the runtime inverse in hud-layout.h.
    points = ([(779 - ((799-x)*9+3)//8, 463 - ((479-y)*9+3)//8)
               for x,y in original] if layout else original)
    if layout:
        group += '-layout'
    require((folder/'hud-study.flag').is_file(), 'requires isolated HudStudy build')
    source = folder/'oil-baseline-direct-profile'
    profile = folder/f'hud-{group}-profile'
    profile.mkdir()
    for name in ('slot0','slot1','slot2','slot3'):
        shutil.copyfile(source/name, profile/name)
    env = {k: v for k, v in os.environ.items() if not k.startswith('RD_')}
    if layout:
        env['RD_HUD_LAYOUT']='1'
        if group=='edge-layout':
            env['RD_PAUSE_TEST']='1'  # includes a pause during the first held tap
    env.update(RD_TEST_PROFILE=str(profile), RD_RATE_TEST='60', RD_TRACE_AUDIO='1',
               RD_TEST_SIZE=size, RD_HUD_POINTS=''.join(f'{x},{y};' for x,y in points),
               RD_DRAW_FRAMES=','.join(str(START+i*PERIOD+6) for i in range(len(points))))
    log = folder/f'hud-{group}.log'
    limit = START+len(points)*PERIOD
    with log.open('wb') as out:
        proc = subprocess.run([folder/'run.exe', 'out/rd-lab/game.so','out/rd-preview/sample.bin',
                               str(limit), folder/f'hud-{group}.bin','155','4'], env=env, cwd=ROOT,
                              stdout=out, stderr=subprocess.STDOUT)
    text = log.read_text(errors='replace')
    require(proc.returncode == 0 and f'PASS GLES2 frames={limit} ' in text,
            f'{log} failed {proc.returncode} {text[-350:]}')


def check_taps(text, group, logical, expected):
    points = GROUPS[group]
    w, h = map(int, logical.split('x'))
    limit = START + len(points)*PERIOD
    require(f'PASS GLES2 frames={limit} ' in text, 'incomplete probe replay')
    shots = [int(t) for t in re.findall(r'^STAMP (\d+) \d+ playSound \d+ lvl_M16_shoot\.ogg$', text, re.M)]
    observed = []
    for i, (x,y) in enumerate(points):
        tick = START+i*PERIOD
        for offset, edge in ((0,2),(8,1)):
            time = (tick+offset)*1000//60
            packet = (edge<<20)|(x<<10)|y
            require(f'INPUT {time} {packet:x}\n' in text, f'missing input {x},{y} edge {edge}')
        ui = boxes(text, tick+6, logical)
        active = DOWN in ui
        require(set(ui) == {SIGHT, DOWN if active else FIRE}, f'no usable HUD at {tick+6}')
        if (x,y) in ((772,454), (772,462)):
            # Match screen.rs exactly. A correct inverse must preserve the
            # guest's selection even beyond the visible fire sprite.
            gx,gy = (x*(w-1)+399)//799, (y*(h-1)+239)//479
            sx,sy,ex,ey = ui[SIGHT][1]
            fire_bottom = ui[DOWN if active else FIRE][1][3]
            require(sx <= gx < ex and sy <= gy < ey and gy >= fire_bottom,
                    f'unexpected sight geometry at {logical} {gx},{gy}')
            print(f'  transport={x},{y} guest={gx},{gy} fireBottom={fire_bottom:g} pressed={active}')
        count = sum(tick*1000//60 <= t < (tick+PERIOD)*1000//60 for t in shots)
        require(count == (2 if active else 0), f'{logical} {x},{y} pressed={active} shots={count}')
        observed.append(str(int(active)))
    decisions = ''.join(observed)
    require(decisions == expected, f'{logical} {group} expected {expected}, observed {decisions}')
    print(f'PASS {logical} {group} fire={decisions}, UI and M16 audio agree')


def audit(folder, size, probes=None, replay=False):
    w,h = map(int, size.split('x'))
    logical = f'{min(1024,(w*480+h//2)//h)}x{min(480,(h*1024+w//2)//w)}'
    require(logical in EXPECTED, 'unverified viewport')
    check_batches(folder, logical)
    for group, expected in zip(GROUPS, EXPECTED[logical], strict=True):
        if replay:
            run(folder, size, group)
        text = ((probes or folder)/f'hud-{group}.log').read_text(errors='replace')
        check_taps(text, group, logical, expected)


if __name__ == '__main__':
    import argparse
    parser = argparse.ArgumentParser()
    parser.add_argument('folder', type=Path)
    parser.add_argument('size')
    parser.add_argument('--audit-only', action='store_true')
    parser.add_argument('--probes', type=Path, help='audit existing logs from a separate probe build')
    args = parser.parse_args()
    require(not args.probes or args.audit_only, 'separate logs only supported during audit')
    audit(args.folder.resolve(), args.size, args.probes, not args.audit_only)
