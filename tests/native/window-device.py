"""Scoped M610BB window test. Never unlock, uninstall, clear data or modify a different build."""
import hashlib
import os
from pathlib import Path
import re
import subprocess
import sys
import time
import uuid
import xml.etree.ElementTree as ET

pkg = 'local.mc2.runner'
stable = Path('out/MC2-Runner-v0.8.0-native.apk')
stable_hash = '29c1d464189abf791a7386e4b32b5d53d7b68bf7ddcd99fc6fc9716244fcd2ca'
adb_path = Path(os.environ['ANDROID_HOME'])/'platform-tools/adb.exe'
launcher = pkg+'/.Runner'
game = pkg+'/local.retrodroid.lab.LiveMenu'


def require(ok, why):
    if not ok:
        raise RuntimeError(why)


def adb(*args, timeout=18):
    result = subprocess.run([str(adb_path), '-s', 'ea1ab155', *args], capture_output=True, timeout=timeout)
    out = result.stdout.decode('utf8', 'replace').strip()
    require(result.returncode == 0, f'adb error {result.returncode}: {out[-200:]} {result.stderr[-140:]}')
    return out


def shell(command):
    return adb('shell', command)


def installed():
    apk = shell('pm path '+pkg).removeprefix('package:')
    require(re.fullmatch(r'/data/app/[\w~./+=-]+/base.apk', apk), 'unexpected installation')
    return shell('sha256sum '+apk).split()[0]


def foreground():
    top = shell("dumpsys activity activities | grep 'topResumedActivity=' | head -1")
    return next((s for s in top.split() if '/' in s), '')


def ready(lock):
    require(shell('getprop ro.product.model') == 'M610BB', 'wrong device')
    policy = shell('dumpsys window policy')
    require('showing=false' in policy and 'interactiveState=INTERACTIVE_STATE_AWAKE' in policy, 'locked or asleep')
    dirs = shell('ls -d /data/local/tmp/rd-* 2>/dev/null || true').splitlines()
    require(dirs == ([lock] if lock else []), 'another device test is active')
    require(foreground().split('/')[0] in {'com.miui.home', 'com.android.settings'},
            'not on launcher or USB setup screen')
    require(not shell('pidof '+pkg+' || true'), 'existing runner process')


def wait_for(read, reason, timeout=16):
    deadline = time.monotonic()+timeout
    while True:
        result = read()
        if result:
            return result
        require(time.monotonic() < deadline, reason)
        time.sleep(.20)


def focused(activity):
    require(foreground() == activity, 'activity changed, stopping input')
    window = shell("dumpsys window | grep 'mCurrentFocus=Window' | head -4")
    require(pkg+'/' in window, 'non-runner focus, stopping input')


def button(activity, text):
    def locate():
        focused(activity)
        data = adb('exec-out', 'uiautomator', 'dump', '/dev/tty')
        end = data.find('</hierarchy>')
        if end < 0:
            return None
        root = ET.fromstring(data[data.index('<?xml'):end+12])
        for el in root.iter('node'):
            a = el.attrib
            if a.get('package') != pkg or a.get('enabled') != 'true':
                continue
            if text not in (a.get('text','')+' '+a.get('content-desc','')):
                continue
            left, top, right, bottom = map(int, re.findall(r'\d+', a['bounds']))
            if 0 <= left < right <= 2436 and 0 <= top < bottom <= 1120:
                return (left+right)//2, (top+bottom)//2
        return None
    x,y = wait_for(locate, 'button not found: '+text)
    focused(activity)
    shell(f'input tap {x} {y}')
    print('TAP', text, x, y, flush=True)


def open_task(oil=False):
    extra=''
    if oil:
        seed=Path('out/rd-drop-7cb01a9375f34d969ccb1c0ec42e2f2e/oil-baseline-direct-profile/slot1').read_bytes()
        require(hashlib.sha256(seed).hexdigest()=='28382e41c1dd21ec76f63df8c50051c1fa4925ab8631bcf8e56fa21003947c6a','unexpected checkpoint')
        extra=' --es oilSeed '+seed.hex()
    shell('am start -W -a android.intent.action.MAIN -c android.intent.category.LAUNCHER -f 0x10200000 -n '+launcher+extra)


def log(pid):
    return shell(f'logcat -d --pid={pid} -t 1600 -s RDWindow:I').splitlines()


def run_trial(pid, enlarged):
    if enlarged:
        button(launcher,'按键布局')
    before = log(pid)
    button(launcher, '启动测试')
    wait_for(lambda: foreground() == game, 'game did not open')
    def sample():
        for row in reversed(log(pid)):
            if row in before:
                break
            if 'frames=' in row and 'controls enabled=' in row:
                require('controls enabled='+str(int(enlarged)) in row, 'layout mismatch')
                require('2436x1120' in row and 'cap=60 mode=direct' in row, 'render mode')
                require('missing=0 errors=0' in row, 'audio error')
                m = re.search(r'\bframes=(\d+)', row)
                if m and int(m[1]) >= 190:
                    return row
        return None
    row = wait_for(sample, 'no live window counters', 24)
    print('SAMPLE',row,flush=True)
    focused(game)
    shell('input tap 1218 560')
    tapped = wait_for(lambda: next((line for line in reversed(log(pid)) if line not in before and
                       'controls enabled='+str(int(enlarged)) in line and ' touches=2 ' in line and
                       'lastDown=0/' in line), None), 'no matching DOWN/UP')
    print('TOUCH',tapped,flush=True)
    if enlarged:
        focused(game)
        shell('input keyevent KEYCODE_HOME')
        wait_for(lambda: foreground().startswith('com.miui.home/'), 'not on home screen')
        open_task()
        wait_for(lambda: foreground() == game, 'window did not return')
        row = wait_for(lambda: next((s for s in reversed(log(pid)) if 'pauses=1 ' in s and
                                   'controls enabled=1' in s and 'frames=' in s and
                                   ' · n=180 ' in s and 'rates end=' in s),None), 'no complete resume window')
        print('RESUME',row,flush=True)
    leave()


def leave():
    focused(game)
    shell('input keyevent KEYCODE_BACK')
    button(game,'返回启动器')
    wait_for(lambda: foreground() == launcher, 'launcher did not return')


def clean(pid):
    previous = set(log(pid))
    button(launcher,'清理本轮测试')
    wait_for(lambda: any('cleanup=true' in s and s not in previous for s in log(pid)), 'cleanup unconfirmed')
    print('PASS cleanup confirmed', flush=True)


def prison(pid):
    """Use the physical display and the app's unmodified pacing and input queue."""
    from window_prison import play
    button(launcher,'按键布局')
    button(launcher,'启动测试')
    wait_for(lambda: foreground() == game, 'game did not open')
    play(Path(sys.argv[1]).parent, adb_path, lambda: focused(game), shell,
         lambda: log(pid), wait_for, require, open_task, foreground, game)
    leave()


def smoke():
    oil=sys.argv[3:]==['--oil']
    open_task(oil)
    wait_for(lambda: foreground() == launcher, 'launcher did not open')
    pid = shell('pidof '+pkg)
    require(pid.isdecimal(), 'no single PID')
    clean(pid)
    try:
        if oil:
            from window_oil import play
            for _ in range(3):
                button(launcher,'按键布局')
            button(launcher,'启动测试')
            wait_for(lambda: foreground() == game, 'oil did not open')
            play(Path(sys.argv[1]).parent, adb_path, lambda: focused(game), shell, lambda: log(pid), wait_for, require)
            leave()
        elif sys.argv[3:] == ['--prison']:
            prison(pid)
        else:
            for enabled in [False, True]:
                run_trial(pid, enabled)
    finally:
        if foreground() == game:
            leave()
        if foreground() == launcher:
            clean(pid)
        else:
            raise RuntimeError('app lost foreground, cannot verify cleanup')


def install(apk):
    require('Success' in adb('install','-r',str(apk),timeout=75), 'installation not confirmed')


def touch_menu():
    # Launcher only. Do not enter the player's campaign or import anything.
    def labels():
        focused(launcher)
        data=adb('exec-out','uiautomator','dump','/dev/tty')
        end=data.find('</hierarchy>')
        if end<0:return []
        root=ET.fromstring(data[data.index('<?xml'):end+12])
        return [n.get('text','')+' '+n.get('content-desc','') for n in root.iter('node') if n.get('package')==pkg]
    open_task()
    wait_for(lambda: foreground()==launcher,'touch launcher failed')
    def check():
        rows=labels()
        return rows if all(any(key in row for row in rows) for key in ('启动游戏','按键布局','存档管理','0.8.1-touch')) else None
    rows=wait_for(check,'missing touch menu')
    print('PASS touch launcher', [s for s in rows if '按键布局' in s or '开镜' in s or '原版' in s],flush=True)
    button(launcher,'按键布局')
    options=wait_for(lambda: [r for r in labels() if '开镜' in r], 'no sight choices')
    require(all(any(str(n)+'%' in row for row in options) for n in (125,150,175)), 'missing sight size')
    print('PASS sight sizes',options,flush=True)


def main():
    require(sys.argv[3:] in ([],['--prison'],['--oil'],['--touch-menu']), 'unknown trial')
    menu=sys.argv[3:]==['--touch-menu']
    trial = Path(sys.argv[1])
    fingerprint = sys.argv[2].lower()
    require(trial.name == ('MC2-Runner-v0.8.1-touch.apk' if menu else 'window-check-short.apk') and
            re.fullmatch('cache-lab-[0-9a-f]{32}',trial.parent.name) and
            trial.resolve().parent.parent == Path('out').resolve(), 'not a private test apk')
    for file, sha in [(stable,stable_hash),(trial,fingerprint)]:
        require(hashlib.sha256(file.read_bytes()).hexdigest() == sha, 'local APK changed')
    require(installed() == stable_hash, 'unexpected starting APK')
    ready(None)
    lock = '/data/local/tmp/rd-window-'+uuid.uuid4().hex
    shell('mkdir -m 700 '+lock)
    try:
        ready(lock)
        require(installed() == stable_hash, 'concurrent installation')
        try:
            install(trial)
            require(installed() == fingerprint, 'wrong window APK')
            print('PASS installed launcher candidate' if menu else 'PASS installed private build',flush=True)
            if menu:touch_menu()
            else:smoke()
        finally:
            current = installed()
            if current == fingerprint:
                try:
                    if foreground() in (game,launcher):
                        shell('am force-stop '+pkg)
                finally:
                    require(installed() == fingerprint, 'concurrent change before restore')
                    install(stable)
            require(installed() == stable_hash, 'different build, no overwrite')
            print('PASS restored 0.8.0',stable_hash,flush=True)
    finally:
        shell('rmdir '+lock+' && test ! -e '+lock)
        print('PASS removed empty reservation',flush=True)


if __name__ == '__main__':
    main()
