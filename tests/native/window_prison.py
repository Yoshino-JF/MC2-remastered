"""Android window regression. All assets and the title cache stay on device."""
import re
import subprocess
import uuid


def point(x,y):
    # Center of the physical pixel bin for the 800 x 480 input grid.
    return int((x+.5)*2436/800), int((y+.5)*1120/480)


def check_resume(rows):
    resumed = [s for s in rows if 'pauses=1 ' in s]
    if not resumed or 'warming up windowMax=0.0ms' not in resumed[0] or any(
            ' · n=1 ' in row for row in resumed):
        raise RuntimeError('missing first resumed swap or partial interval')
    if ' · n=180 ' not in resumed[-1] or 'rates end=' not in resumed[-1]:
        raise RuntimeError('incomplete resumed sample')


def play(work, adb, focused, shell, log, wait_for, require, open_task, foreground, game):
    out = work/('prison-'+uuid.uuid4().hex)
    out.mkdir()
    print('PRISON',out,flush=True)

    def capture(name):
        focused()
        info = shell("dumpsys display | grep 'DisplayDeviceInfo.*1120 x 2436' | head -1")
        display = re.search(r'uniqueId="local:(\d+)"', info)
        if not display:
            print('No verified primary display; skipping optional capture',flush=True)
            return
        data = subprocess.check_output([str(adb),'-s','ea1ab155','exec-out','screencap',
                                        '-d',display[1],'-p'],timeout=10)
        focused()
        offset = data.find(b'\x89PNG\r\n\x1a\n')
        if offset < 0:
            print('No PNG; skipping optional capture',len(data),flush=True)
            return
        png = data[offset:]
        size = int.from_bytes(png[16:20],'big'),int.from_bytes(png[20:24],'big')
        print('CAPTURE',name,size,'prefix',offset,flush=True)
        require(size==(2436,1120), 'unexpected screen')
        (out/(name+'.png')).write_bytes(png)

    def tap(x,y):
        focused()
        px,py = point(x,y)
        shell(f'input tap {px} {py}')

    def swipe(x,y,u,v,ms):
        focused()
        px,py = point(x,y)
        tx,ty = point(u,v)
        shell(f'input swipe {px} {py} {tx} {ty} {ms}')

    seen = set()
    def sample():
        found = None
        for row in log():
            if 'controls enabled=' not in row or ' frames=' not in row:
                continue
            if row not in seen:
                with (out/'window.log').open('a', encoding='utf-8') as f:
                    f.write(row+'\n')
                seen.add(row)
            require('2436x1120' in row and 'cap=60 mode=direct' in row and
                    'controls enabled=1' in row and 'missing=0 errors=0' in row, 'window state')
            found = dict(re.findall(r'\b(\w+)=(\S+)',row))
        return found

    def until(name, predicate, limit=22):
        def ready():
            r = sample()
            return r if r and predicate(r) else None
        r = wait_for(ready,name,limit)
        print(name,*(k+'='+r.get(k,'-') for k in ['frames','writes','decoded','stick','fire','mapped',
              'from','to','release','swapFPS','pauses']),flush=True)
        return r

    def frame(n):
        return until('at'+str(n),lambda r:int(r['frames'])>=n,35)

    frame(190)
    tap(400,240)
    frame(405)
    tap(692,121)
    frame(570)
    tap(720,177)
    frame(1500)
    capture('briefing')
    tap(714,429)
    frame(1975)
    tap(740,24)
    frame(2430)
    swipe(640,240,160,240,230)
    frame(2720)
    tap(33,452)
    frame(3320)
    capture('before')
    first = until('stick',lambda r:int(r['stick'])>0,12)
    require(first['mapped']=='0/0/0','unexpected mapping during intro')
    swipe(162,307,162,166,750)
    moved = until('drag',lambda r:r['mapped'].startswith('1/') and r['mapped'].endswith('/1'),5)
    require(moved['from']=='162,307' and moved['to']=='140,340' and moved['release']=='140,215' and
            int(moved['mapped'].split('/')[1])>0,'wrong gesture')
    capture('drag')
    focused()
    shell('input keyevent KEYCODE_HOME')
    wait_for(lambda: foreground().startswith('com.miui.home/'),'home not reached')
    open_task()
    wait_for(lambda: foreground()==game,'return failed')
    after = until('resume',lambda r:r['pauses']=='1' and r.get('n')=='180' and 'swapFPS' in r)
    require(after['mapped']==moved['mapped'] and after['audio']=='1','state lost')
    check_resume((out/'window.log').read_text(encoding='utf8').splitlines())
    print('PASS real window stick press/move/release and resumed sampling',flush=True)
