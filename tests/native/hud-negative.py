"""Mutation checks for real probe logs. The input file stays read-only."""
from pathlib import Path
import re
import runpy
import sys

study = runpy.run_path(str(Path(__file__).with_name('hud-study.py')))
text = Path(sys.argv[1]).read_text(errors='replace')
logical = sys.argv[2]
expected = study['EXPECTED'][logical][1]


def check(data):
    study['check_taps'](data, 'edge', logical, expected)


check(text)
first = next(line for line in text.splitlines() if line.startswith('HUD_BOX 3966 ')
             and line.endswith('uv='+study['DOWN']))
for name, changed, message in [
    ('missing touch', text.replace('INPUT 66000 ', 'MISSING ', 1), 'missing input'),
    ('missing shot', re.sub(r'STAMP 66083 (\d+) playSound (\d+) lvl_M16_shoot\.ogg',
                            'MISSING', text, count=1), 'shots=1'),
    ('unknown atlas', text.replace(first, first.replace(study['ATLAS'],'deadbeef')), 'no usable HUD'),
    ('duplicate sprite', text.replace(first, first+'\n'+first), 'ambiguous control'),
    ('cutscene', text.replace(first,''), 'no usable HUD'),
    ('wrong viewport', text.replace(first, first.replace(logical,'1x1')), 'unexpected logical size'),
    ('truncated replay', text.replace('PASS GLES2','STOP GLES2'), 'incomplete probe replay'),
]:
    try:
        check(changed)
    except RuntimeError as error:
        if message not in str(error):
            raise
    else:
        raise RuntimeError(f'accepted invalid result: {name}')
print('PASS rejected all seven invalid HUD traces')
