"""Desktop-only touch streams. Each replay owns an isolated profile."""
import os
import argparse
from pathlib import Path
import shutil
import subprocess

ROOT = Path(__file__).resolve().parents[2]
PRISON = [(2720,0,2,33,452),(2726,0,1,33,452),
          (3320,0,2,140,340),(3325,0,3,140,215),(3335,1,2,798,211),
          (3340,1,3,690,250),(3345,1,3,610,310),(3350,1,1,610,310),
          (3360,0,3,196,263),(3380,0,1,196,263)]
OIL = [(3940,0,2,140,340),(3945,0,3,140,215),
       (3960,1,2,734,395),(3970,0,3,176,260),
       (3980,1,1,734,395),(4000,0,1,176,260),
       (4010,1,2,798,211),(4015,1,3,690,250),(4020,1,3,610,310),(4025,1,1,610,310)]
SAMPLES = {
    'prison': [2710,2900,3130,3319,3322,3332,3355,3370,3382,3400,3449],
    'oil': [3935,3943,3955,3966,3976,3985,4005,4022,4039],
}


def run(folder, size, name, events, samples, limit, oil=False, layout=False, audit=False):
    profile = folder/(name+'-profile')
    profile.mkdir()
    if oil:
        for slot in range(4):
            key = f'slot{slot}'
            shutil.copyfile(folder/'oil-baseline-direct-profile'/key, profile/key)
    env = {k:v for k,v in os.environ.items() if not k.startswith('RD_')}
    env.update(RD_TEST_PROFILE=str(profile), RD_RATE_TEST='60', RD_TRACE_AUDIO='1',
               RD_TEST_SIZE=size, RD_DRAW_FRAMES=','.join(map(str,samples)),
               RD_HUD_GESTURES=''.join('%d,%d,%d,%d,%d;' % row for row in sorted(events)))
    if layout:
        env.update(RD_HUD_LAYOUT='1',RD_PAUSE_TEST='1')
    if audit:
        env['RD_HUD_AUDIT']='1'
    if name.startswith('corridor'):
        env['RD_HUD_CORRIDOR']='1'
    log = folder/(name+'.log')
    with log.open('wb') as out:
        proc = subprocess.run([folder/'run.exe','out/rd-lab/game.so','out/rd-preview/sample.bin',
                               str(limit),folder/(name+'.bin'),'155','4' if oil else '2'],
                              env=env,cwd=ROOT,stdout=out,stderr=subprocess.STDOUT)
    text = log.read_text(errors='replace')
    if proc.returncode or f'PASS GLES2 frames={limit} ' not in text:
        raise RuntimeError(f'{log} failed {proc.returncode} {text[-350:]}')
    print(f'PASS {name} {size} {limit} frames',flush=True)


def physical(events, oil):
    for t,slot,action,x,y in events:
        if not oil and slot==0 and 3320<=t<=3380:
            x=4+(x*9+4)//8
            y=463-((479-y)*9+3)//8
        elif oil and slot==1 and 3960<=t<=3980:
            x=779-((799-x)*9+3)//8
            y=463-((479-y)*9+3)//8
        yield t,slot,action,x,y


def replay(folder,size):
    for oil,scene,events,limit in [(False,'prison',PRISON,3450),(True,'oil',OIL,4040)]:
        for layout in (False,True):
            stream=list(physical(events,oil)) if layout else events
            run(folder,size,'gesture-'+scene+('-layout' if layout else ''),stream,
                SAMPLES[scene],limit,oil,layout)


def require(ok, message):
    if not ok:
        raise RuntimeError(message)


def check_pair(control,trial,scene,limit,pauses):
    a,b=[p.with_suffix('.log').read_text(errors='replace').splitlines() for p in (control,trial)]
    for lines in (a,b):
        require(lines[-1].startswith(f'PASS GLES2 frames={limit} '), f'{scene} incomplete replay')
    require(a[-1].split(' color_bins=')[0]==b[-1].split(' color_bins=')[0],f'{scene} counters')
    require(a.count('RESUME_TEST')==0 and b.count('RESUME_TEST')==pauses,f'{scene} resume count')
    def records(lines):
        return [x for x in lines if x.startswith(('INPUT ','STAMP ','LOAD ','SAVE ','HUD_BOX ','HUD_CORRIDOR '))]
    require(records(a)==records(b),f'{scene} input, audio, save or source geometry changed')
    for slot in range(4):
        paths=[p.with_name(p.name+'-profile')/f'slot{slot}' for p in (control,trial)]
        require(all(p.is_file() for p in paths) or (scene!='oil' and slot in (0,3) and
                all(not p.exists() for p in paths)),f'{scene} missing slot {slot}')
        if paths[0].exists():
            require(paths[0].read_bytes()==paths[1].read_bytes(),f'{scene} changed slot {slot}')
    return b


def verify(folder,size,oil):
    scene,events,limit=('oil',OIL,4040) if oil else ('prison',PRISON,3450)
    control,trial=[folder/('gesture-'+scene+suffix) for suffix in ('','-layout')]
    b=check_pair(control,trial,scene,limit,7 if oil else 6)
    def packet(row):
        _,slot,action,x,y=row
        return ((action<<20)|(x<<10)|y)<<(32*slot)
    raw=list(physical(events,oil))
    expected=[f'HUD_INPUT {row[0]} {packet(touch):x} {packet(row):x}' for row,touch in zip(events,raw,strict=True)]
    actual=[l for l in b if l.startswith('HUD_INPUT ') and int(l.split()[1])>=2510]
    require(actual==expected,f'{scene} physical gesture mapping differs')
    stick=[line for line in b if line.startswith('HUD_STICK ')]
    fire=[line for line in b if line.startswith('HUD_LAYOUT ')]
    if oil:
        require(not stick and fire==[f'HUD_LAYOUT {f} parts=4' for f in SAMPLES[scene]],
                'unexpected stationary oilrig controls')
        require(any(s.startswith('HUD_BOX 3966 ') and s.endswith('uv=24,748,164,884') for s in b),
                'missing pressed fire sprite')
        cues=[int(l.split()[1]) for l in b if l.startswith('STAMP ') and 'lvl_M16_shoot.ogg' in l]
        require(len(cues)==4 and all(66000<=t<66666 for t in cues),'unexpected M16 burst')
    else:
        require(not fire and stick==[f'HUD_STICK {f} parts={3 if 3320<f<3380 else 2}'
                for f in SAMPLES[scene] if f>=3130],'invalid idle, active or released stick')
        def ring(f):
            matches=[s.split('xy=')[1].split()[0] for s in b if s.startswith(f'HUD_BOX {f} ')
                     and s.endswith('uv=1870,2,2046,176')]
            require(len(matches)==1, f'ambiguous ring {f}')
            return tuple(map(float,matches[0].split(',')))
        require(ring(3319)==ring(3449) and ring(3332)[1]<ring(3319)[1]-50 and
                ring(3370)[0]>ring(3319)[0]+20,'stick did not deflect and recenter')
        cues=[int(l.split()[1]) for l in b if l.startswith('STAMP ') and 'foot_step' in l]
        require(len(cues)==3 and all(55333<=t<56400 for t in cues),'missing prison steps')
    width,height=map(int,size.split('x'))
    original,moved=[memoryview(p.with_suffix('.bin').read_bytes()).cast('I') for p in (control,trial)]
    require(len(original)==len(moved)==width*height,'invalid frame size')
    changes=0
    for y in range(height):
        row=y*width
        lo,hi=(4*width//5,width) if oil else (0,width//3)
        if y<height//2:
            lo=hi=0
        require(original[row:row+lo]==moved[row:row+lo] and
                original[row+hi:row+width]==moved[row+hi:row+width], f'{scene} pixel outside controls at {y}')
        changes+=sum(original[i]!=moved[i] for i in range(row+lo,row+hi))
    require(changes>1000,f'{scene} no visible movement')
    print(f'PASS {scene} {size} gestures, edge swipe, {len(cues)} audio cues, {changes} changed pixels inside controls')


def corridor(folder,size,execute):
    # An isolated checkpoint jump, not a continuous campaign playthrough.
    # Verify that the layout retires when the scripted sequence takes over.
    samples=[3320,3400,3570,3700,3890,4000,4150,4300,4500,4700,4900,5100,5300,5500,5790]
    if execute:
        for layout in (False,True):
            name='corridor-layout' if layout else 'corridor'
            run(folder,size,name,PRISON[:2],samples,5800,layout=layout)
    a,b=folder/'corridor',folder/'corridor-layout'
    lines=check_pair(a,b,'corridor',5800,7)
    require([x.split()[1] for x in lines if x.startswith('HUD_CORRIDOR ')]==['3300','3380','3540'],
            'missing corridor setup')
    require([x for x in lines if x.startswith(('HUD_STICK ','HUD_LAYOUT '))]==
            [f'HUD_STICK {t} parts=2' for t in (3320,3400,3570)],'unexpected controls during cut')
    w,h=map(int,size.split('x'))
    require(a.with_suffix('.bin').stat().st_size==w*h*4 and
            a.with_suffix('.bin').read_bytes()==b.with_suffix('.bin').read_bytes(),
            'corridor fallback changed final pixels')
    print(f'PASS {size} corridor transition, no residual control transform, exact final pixels')


if __name__=='__main__':
    parser=argparse.ArgumentParser()
    parser.add_argument('folder',type=Path)
    parser.add_argument('size')
    parser.add_argument('--audit-only',action='store_true')
    parser.add_argument('--corridor',action='store_true')
    args=parser.parse_args()
    if not args.audit_only:
        replay(args.folder.resolve(),args.size)
    for oil in (False,True):
        verify(args.folder,args.size,oil)
    if args.corridor:
        corridor(args.folder.resolve(),args.size,not args.audit_only)
