"""Reject corrupt comparison evidence without altering the recorded runs."""
from pathlib import Path
from unittest.mock import patch
import runpy
import sys

check=runpy.run_path(str(Path(__file__).with_name('hud-bindings.py')))['audit']
folder=Path(sys.argv[1])
size=sys.argv[2]
scene=sys.argv[3]
reference=Path(sys.argv[4])
check(folder,size,scene,reference)
read=Path.read_text
for mode,source,replaced,reason in [
    ('check','verified=','verified=0 missing=','missing GL state checks'),
    ('check','atlas=','atlas=0 wrong=','atlas disagrees'),
    ('fast','audit=0','audit=1','fast path used validation'),
    ('off','updates=0','updates=1','disabled tracker performed work'),
    ('fast','HUD_BIND ','DRAW bogus\nHUD_BIND ','unexpected draw readback'),
    ('fast','HUD_INPUT ','MISSING ','physical input mismatch'),
    ('fast','\nINPUT ','\nMISSING ','guest divergence'),
    ('fast','HUD_BIND ','MISSING ','missing or duplicate'),
]:
    def mutate(p,*args,**kwargs):
        text=read(p,*args,**kwargs)
        return text.replace(source,replaced,1) if p.name==f'{scene}-{mode}.log' else text
    with patch.object(Path,'read_text',mutate):
        try:
            check(folder,size,scene,reference)
        except RuntimeError as error:
            if reason not in str(error):
                raise
        else:
            raise RuntimeError(f'accepted {mode} {source}')
print('PASS eight invalid binding comparisons rejected')
