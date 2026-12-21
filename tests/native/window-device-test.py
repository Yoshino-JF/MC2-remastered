"""Exercise failure paths without spawning adb or touching the connected phone."""
import runpy
import os
import sys
from window_prison import check_resume, point
from pathlib import Path
from unittest.mock import patch

with patch.dict(os.environ, {'ANDROID_HOME': 'no-device'}):
    ctx = runpy.run_path(str(Path(__file__).with_name('window-device.py')))
main = ctx['main']
target = Path(sys.argv[1])
fingerprint = sys.argv[2].lower()
stable = ctx['stable']
for scenario in ('pass','locked','busy','wrong','install_error','interrupted','changed','bad_return'):
    calls = []
    state = ['other' if scenario=='wrong' else ctx['stable_hash']]

    def install(apk):
        calls.append('restore' if apk==stable else 'install')
        if apk==target:
            state[0] = fingerprint
            if scenario=='install_error':
                raise RuntimeError('interrupted install')
        elif scenario!='bad_return':
            state[0] = ctx['stable_hash']

    def ready(lock):
        if scenario=='busy' and lock:
            raise RuntimeError('another task')
        if scenario=='locked':
            raise RuntimeError('locked')

    def smoke():
        calls.append('smoke')
        if scenario=='interrupted':
            raise KeyboardInterrupt()
        if scenario=='changed':
            state[0]='other'

    def shell(command):
        assert command.startswith(('mkdir -m 700 /data/local/tmp/rd-window-', 'rmdir /data/local/tmp/rd-window-'))
        calls.append(command.split()[0])

    failed = False
    with patch.object(sys, 'argv', ['test',str(target),fingerprint]), patch.dict(main.__globals__,
            dict(install=install, ready=ready, smoke=smoke, shell=shell, foreground=lambda:'',
                 installed=lambda:state[0], print=lambda *args,**kw:None,
                 adb=lambda *args,**kw:(_ for _ in ()).throw(AssertionError('unexpected device call')))):
        try:
            main()
        except (RuntimeError, KeyboardInterrupt):
            failed = True
    assert failed == (scenario != 'pass'), (scenario,calls)
    if scenario in ('wrong','locked'):
        assert calls==[], calls
    elif scenario=='busy':
        assert calls==['mkdir','rmdir'], calls
    elif scenario=='changed':
        assert calls==['mkdir','install','smoke','rmdir'] and state[0]=='other', calls
    elif scenario=='install_error':
        assert calls==['mkdir','install','restore','rmdir'], calls
    else:
        assert calls==['mkdir','install','smoke','restore','rmdir'], calls
print('PASS eight mock device flows: guards, interruption, rollback and foreign-package protection')
for x,y in [(0,0),(162,307),(162,166),(799,479)]:
    px,py=point(x,y)
    assert (px*800//2436,py*480//1120)==(x,y)
full='pauses=1 59.9 FPS · n=180 rates end=3963'
warm='pauses=1 warming up windowMax=0.0ms'
check_resume([warm,full])
for sequence in [[full],[warm],['pauses=1 427.1 FPS · n=1 rates warming up',full]]:
    try:
        check_resume(sequence)
    except RuntimeError:
        continue
    raise AssertionError('accepted incomplete or partial window')
print('PASS physical coordinate round trips and resumed sample guard')
