"""Check fail-closed behavior without changing stored replay evidence."""
from pathlib import Path
import runpy
import sys
from unittest.mock import patch

study = runpy.run_path(str(Path(__file__).with_name('hud-gestures.py')))
folder = Path(sys.argv[1])
size = sys.argv[2]
real_read = Path.read_text
real_bytes = Path.read_bytes


def attempt(oil, message):
    try:
        study['verify'](folder,size,oil)
    except RuntimeError as error:
        if message not in str(error):
            raise
    else:
        raise RuntimeError(f'accepted invalid sample: {message}')


for oil in (False,True):
    study['verify'](folder,size,oil)

for oil, key, expected in [
    (False,'HUD_STICK 3370 parts=3','invalid idle'),
    (False,'HUD_INPUT 3345 ','physical gesture'),
    (True,'HUD_INPUT 3960 ','physical gesture'),
    (True,'HUD_LAYOUT 3976 parts=4','unexpected stationary'),
    (True,'RESUME_TEST','resume count'),
    (False,'STAMP ','input, audio'),
]:
    def read_text(path,*args,**kwargs):
        data=real_read(path,*args,**kwargs)
        return data.replace(key,'REMOVED ',1) if path.name.endswith('-layout.log') else data
    with patch.object(Path,'read_text',read_text):
        attempt(oil,expected)

for mode,expected in [('unchanged','no visible movement'),('leak','pixel outside'),('slot','changed slot')]:
    def read_bytes(path):
        if mode=='unchanged' and path.name=='gesture-prison-layout.bin':
            return real_bytes(folder/'gesture-prison.bin')
        data=real_bytes(path)
        if (mode=='leak' and path.name=='gesture-prison-layout.bin') or (
                mode=='slot' and path.name=='slot1' and path.parent.name.endswith('-layout-profile')):
            return bytes([data[0]^1])+data[1:]
        return data
    with patch.object(Path,'read_bytes',read_bytes):
        attempt(False,expected)

print('PASS rejected nine invalid gesture traces, framebuffers and save comparisons')
