"""Read a pinned desktop checkpoint via Intent. Only the private build accepts it."""
from window_prison import point
import re
import subprocess
import uuid


def play(work, adb, focused, shell, log, wait_for, require):
    out=work/('oil-'+uuid.uuid4().hex)
    out.mkdir()
    print('OIL',out,flush=True)
    seen=set()
    def sample():
        found=None
        for row in log():
            if 'controls enabled=' not in row or ' frames=' not in row:
                continue
            if row not in seen:
                with (out/'window.log').open('a',encoding='utf8') as f:
                    f.write(row+'\n')
                seen.add(row)
            require('2436x1120' in row and 'cap=60 mode=direct' in row and
                    'preset=3 ' in row and 'missing=0 errors=0' in row and 'save=5 ' in row,'oil state')
            found=dict(re.findall(r'\b(\w+)=(\S+)',row))
        return found

    def until(n):
        def ready():
            r=sample()
            return r if r and int(r['frames'])>=n else None
        r=wait_for(ready,'no progress to '+str(n),55)
        print(*(k+'='+r.get(k,'-') for k in ['frames','plays','pressed','mapped','to','peakFingers',
               'dualFrames','contactPeak','weaponGestures','swapFPS','fire','writes']),flush=True)
        return r
    def tap(x,y):
        focused()
        px,py=point(x,y)
        shell(f'input tap {px} {py}')
    display=re.search(r'uniqueId="local:(\d+)"',shell("dumpsys display | grep 'DisplayDeviceInfo.*1120 x 2436' | head -1"))
    require(display,'no primary display')
    def capture(name):
        focused()
        raw=subprocess.check_output([str(adb),'-s','ea1ab155','exec-out','screencap','-d',display[1],'-p'],timeout=10)
        focused()
        i=raw.find(b'\x89PNG\r\n\x1a\n')
        require(i>=0 and int.from_bytes(raw[i+16:i+20],'big')==2436 and int.from_bytes(raw[i+20:i+24],'big')==1120,'unexpected image')
        (out/(name+'.png')).write_bytes(raw[i:])

    until(190);tap(400,240)
    until(420);tap(726,86)
    until(1500);tap(715,430)
    until(3800)
    fired=until(4070);capture('burst')
    scoped=until(4200);capture('scope')
    restored=until(4400);capture('normal')
    result=until(4640);capture('weapon')
    look=until(4880);capture('look')
    require(int(fired['pressed'])>0 and int(fired['dualFrames'])>0,'no two-finger firing')
    require(fired['pressed']==scoped['pressed']==restored['pressed'],'aim also pressed fire')
    require(scoped['to']==restored['to']=='772,462' and restored['mapped']=='3/0/3','sight input')
    require(result['contactPeak']=='3' and result['weaponGestures']=='1','third contact missing')
    require(look['pressed']==result['pressed']==restored['pressed'],'switch or pan fired')
    require(look['to']=='490,225' and look['mapped']=='4/2/4','relative look in old fire area')
    require(result['peakFingers']=='2' and result['audio']=='1','guest contacts or mixer')
    print('PASS window burst, independent sight taps, third-contact dispatch and pan; check captures for game response',flush=True)
