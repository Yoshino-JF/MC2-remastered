"""Compare event timing on a copy of the desktop oilrig checkpoint, after build-preview.ps1."""
import argparse
import concurrent.futures
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
LAB = ROOT / 'out/rd-preview'


def replay(hz, source, folder, angle, study):
    profile = folder / f'profile-{hz}'
    profile.mkdir()
    for slot in source.glob('slot[0-3]'):
        shutil.copyfile(slot, profile / slot.name)
    env = dict(os.environ, RD_RATE_TEST=str(hz), RD_TRACE_AUDIO='1',
               RD_TEXTURE_STATS='1', RD_TEST_PROFILE=str(profile), RD_TEST_SCALE='1')
    env.pop('RD_TEST_SIZE', None)
    env.pop('RD_DRAW_FRAMES', None)
    if study:
        # Same timestamps in the two replays. Frame numbers are one-based.
        frames=[1 + (tick*hz)//60 for tick in (2759,3899,3949,3979,4099,4159)]
        env['RD_DRAW_FRAMES']=','.join(map(str,frames))
    env['PATH'] = str(angle) + os.pathsep + env['PATH']
    log = folder / f'{hz}.log'
    with log.open('wb') as out:
        subprocess.run([LAB/'frame.exe', ROOT/'out/rd-lab/game.so', LAB/'sample.bin',
                        '4260', folder/f'{hz}.bin', '155', '4'], env=env, cwd=ROOT,
                       stdout=out, stderr=subprocess.STDOUT, check=True)
    rows = log.read_text(errors='replace').splitlines()
    def require(ok, reason):
        if not ok:
            raise ValueError(f'{reason}: {log}')
    require(any(line.startswith(f'PASS GLES2 frames={hz*71} ') and ' touches=8 ' in line for line in rows), 'frame/input count')
    require(any(re.match(r'SESSION save=[1-9]\d* .*missing=0 errors=0', line) for line in rows), 'audio or save')
    require(not any(line.startswith('POLL ') for line in rows), 'clock advanced within measured frames')
    inputs = [int(line.split()[1]) for line in rows if line.startswith('INPUT ')]
    require(inputs[-2:] == [66000,69000], 'fire input')
    cues = {}
    keys = {}
    mips = 0
    for line in rows:
        if line.startswith('STAMP '):
            _, clock, extra, op, _, name = line.split()
            if int(clock) >= 25000 and op in ('loadMusic', 'playSound'):
                require(extra == '0', 'clock drift')
                cues.setdefault(name, []).append(int(clock))
        if line.startswith('TEX '):
            _, sub, level, w, h, fmt, kind, bpp, present, key = line.split()
            if level != '0':
                mips += 1
            elif sub == '0' and present == '1' and fmt in ('6407','6408'):
                keys[(w,h,fmt,kind,key)] = int(w)*int(h)*int(bpp)
    base = cues['mus_oilrig_idle.ogg'][0]
    times = [cues[name][0]-base for name in ('CIN_L02_C01_01_LEWIS.ogg',
             'lvl_M16_reload.ogg','CIN_L02_C01_06_LEWIS.ogg')]
    shots = cues['lvl_M16_shoot.ogg']
    require(len(shots)==30 and 66000 <= min(shots) < max(shots) <= 69000, 'expected a full burst')
    span = shots[-1]-shots[0]
    expected = f'oilMs voice={times[0]} reload={times[1]} line6={times[2]} M16cues=30 spanMs={span}'
    require(expected in rows, 'device telemetry differs from raw event trace')
    if study:
        draws=[line for line in rows if line.startswith('DRAW ')]
        require({int(r.split()[1]) for r in draws}==set(frames),'missing draw observations')
        for name,key in [('rifle','8f7bc4e3c3923cfd'),('arms','fe7a2df53ed219a1')]:
            coverage=set()
            for frame in frames[1:]:
                matches=[r for r in draws if r.startswith(f'DRAW {frame} ') and '/'+key+' ' in r]
                require(len(matches)==1 and ' uvTexels=' in matches[0], 'missing '+name)
                coverage.add(int(re.search(r'uvTexels=(\d+)',matches[0])[1]))
            require(len(coverage)==1 and min(coverage)>0,'inconsistent UV coverage for '+name)
            print(hz,name,key,'UV texel centers',min(coverage),flush=True)
    return times + [span], keys, mips


if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('profile', type=Path, help='isolated profile from resume-audio.ps1')
    parser.add_argument('--jobs', type=int, default=2)
    parser.add_argument('--study',action='store_true',help='sample draw stats in the two playable modes')
    opt = parser.parse_args()
    if not any(opt.profile.glob('slot[0-3]')):
        parser.error('No desktop test slots')
    angle = max((p for p in (Path(os.environ['LOCALAPPDATA'])/'Programs/Microsoft VS Code').glob('*/libEGL.dll')
                 if (p.parent/'libGLESv2.dll').exists()), key=lambda p:p.stat().st_mtime).parent
    folder = Path(tempfile.mkdtemp(prefix='rd-rates-', dir=ROOT/'out'))
    print(folder, flush=True)
    with concurrent.futures.ThreadPoolExecutor(max_workers=opt.jobs) as pool:
        rates=(60,90) if opt.study else (60,90,100,120)
        runs = {hz:pool.submit(replay,hz,opt.profile,folder,angle,opt.study) for hz in rates}
        print('FPS voiceMs reloadMs line6Ms burstMs | baseTextures MiB mipUploads')
        for hz, job in runs.items():
            values, keys, mips = job.result()
            print(hz, *values, '|', len(keys), round(sum(keys.values())/2**20,2), mips, flush=True)
            if hz == 60:
                baseline = values
            elif abs(values[2]-baseline[2]) > 250 or abs(values[3]-baseline[3]) > 100:
                print(f'WARNING {hz} FPS: measured event timing differs from 60 FPS')
    shared = set.intersection(*(set(job.result()[1]) for job in runs.values()))
    print('Shared color upload fingerprints',len(shared))
