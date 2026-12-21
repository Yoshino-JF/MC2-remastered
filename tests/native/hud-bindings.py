"""Validate HUD binding tracking with the original, diagnostic and cached paths.

The diagnostic independently asks GLES and fingerprints all uploads. The cached
and disabled runs must be unsampled (no glReadPixels between draw calls).
"""
from pathlib import Path
import argparse
import hashlib
import runpy

gestures=runpy.run_path(str(Path(__file__).with_name('hud-gestures.py')))
require=gestures['require']
CASES={
    'prison': (3450,gestures['PRISON'],6),
    'oil': (4040,gestures['OIL'],7),
    'corridor': (5800,gestures['PRISON'][:2],7),
}


def replay(folder,size,scene):
    limit,events,_=CASES[scene]
    oil=scene=='oil'
    for mode in ('check','fast','off'):
        physical=list(gestures['physical'](events,oil)) if mode!='off' else events
        gestures['run'](folder,size,scene+'-'+mode,physical,[],limit,oil,mode!='off',mode=='check')


def digest(path):
    return hashlib.sha256(path.read_bytes()).digest()


def result(path,size,limit,pauses):
    lines=path.with_suffix('.log').read_text(errors='replace').splitlines()
    require(lines and lines[-1].startswith(f'PASS GLES2 frames={limit} '),f'incomplete {path}')
    require(lines.count('RESUME_TEST')==pauses,f'unexpected resumes {path}')
    raw=path.with_suffix('.bin')
    w,h=map(int,size.split('x'))
    require(raw.stat().st_size==w*h*4,f'bad image extent {raw}')
    slots=path.with_name(path.name+'-profile')
    saves=sorted((p.name,digest(p)) for p in slots.glob('slot[0-3]'))
    require(saves,f'no profile {slots}')
    inputs=[l for l in lines if l.startswith(('INPUT ','STAMP ','LOAD ','SAVE ','HUD_CORRIDOR '))]
    require(any(l.startswith('INPUT ') for l in inputs) and any(l.startswith('STAMP ') for l in inputs),
            f'missing trace {path}')
    return (lines[-1].split(' color_bins=')[0],inputs,saves),digest(raw),lines


def counters(lines):
    entries=[l for l in lines if l.startswith('HUD_BIND ')]
    require(len(entries)==1,'missing or duplicate binding report')
    require(not any(l.startswith(('HUD_BOX ','DRAW ')) for l in lines),'unexpected draw readback')
    return {k:int(v) for k,v in (field.split('=') for field in entries[0].split()[1:])}


def audit(folder,size,scene,reference=None):
    limit,_,pauses=CASES[scene]
    modes=('check','fast','off')
    runs=[result(folder/(scene+'-'+m),size,limit,0 if m=='off' else pauses) for m in modes]
    require(runs[0][0]==runs[1][0]==runs[2][0],f'{scene} guest divergence')
    streams=[[l for l in lines if l.startswith('HUD_INPUT ')] for _,_,lines in runs]
    require(streams[0] and streams[0]==streams[1] and not streams[2],f'{scene} physical input mismatch')
    require(any(l.split()[2]!=l.split()[3] for l in streams[0])==(scene!='corridor'),
            f'{scene} unexpected touch transform')
    require(runs[0][1]==runs[1][1],f'{scene} validation changed pixels')
    require((runs[0][1]==runs[2][1])==(scene=='corridor'),f'{scene} unexpected final HUD')
    checked,fast,off=[counters(r[2]) for r in runs]
    require(not any(off.values()),'disabled tracker performed work')
    require(checked['audit']==1 and checked['verified']==checked['candidates']>0,'missing GL state checks')
    require(fast['enabled']==1 and fast['audit']==fast['verified']==0,'fast path used validation')
    for key in fast:
        if key not in ('audit','verified'):
            require(fast[key]==checked[key],f'{scene} {key} disagrees with GLES')
    require(fast['candidates']>=fast['atlas']>=fast['transforms']>0,'no layout applied')
    require(fast['extraLookups']==0,'unexpected attribute lookup')
    require(fast['updates']>=fast['hints']>fast['hashes']>=1 and
            fast['bytes']==fast['hints']*1024+fast['hashes']*2048*2048*4,'atlas filter not exercised')
    if reference:
        base=scene if scene=='corridor' else 'gesture-'+scene
        for index,suffix in ((1,'-layout'),(2,'')):
            old=result(reference/(base+suffix),size,limit,pauses if suffix else 0)
            require(old[:2]==runs[index][:2],f'{scene} legacy comparison failed: {suffix}')
    print(f"PASS {scene} draws={fast['candidates']} matched={fast['atlas']} "
          f"transforms={fast['transforms']} hashes={fast['hashes']}/{fast['hints']} "
          f"bytes={fast['bytes']} extraLookups=0 legacy={bool(reference)}")


if __name__=='__main__':
    parser=argparse.ArgumentParser()
    parser.add_argument('folder',type=Path)
    parser.add_argument('size')
    parser.add_argument('--scene',choices=CASES)
    parser.add_argument('--audit-only',action='store_true')
    parser.add_argument('--reference',type=Path)
    args=parser.parse_args()
    for scene in ([args.scene] if args.scene else CASES):
        if not args.audit_only:
            replay(args.folder.resolve(),args.size,scene)
        audit(args.folder,args.size,scene,args.reference)
