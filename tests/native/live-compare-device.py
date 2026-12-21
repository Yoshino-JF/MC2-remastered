"""Run a private offscreen comparison. Only synthetic test slots go on disk."""
from pathlib import Path
import hashlib
import base64
import os
import re
import subprocess
import sys

serial, folder, seed = sys.argv[1:]
folder, seed = Path(folder), Path(seed)
if not re.fullmatch(r'compare-live-[a-f0-9]{32}', folder.name) or folder.resolve().parent != Path('out').resolve():
    raise RuntimeError('requires private compare-live directory under out')
adb = [os.path.join(os.environ['ANDROID_HOME'], 'platform-tools', 'adb.exe'), '-s', serial]


def run(*args):
    return subprocess.check_output([*adb, *args], timeout=30, text=True).strip()


def eligible():
    if run('shell', 'getprop', 'ro.product.model') != 'M610BB':
        raise RuntimeError('wrong test device')
    if run('shell', "dumpsys activity activities | grep -E 'topResumedActivity|mResumedActivity' | grep 'local.mc2.runner' || true"):
        raise RuntimeError('runner foreground')
    if run('shell', "ls -d /data/local/tmp/rd-quality-* 2>/dev/null || true"):
        raise RuntimeError('quality run active')
    apk = run('shell', 'pm', 'path', 'local.mc2.runner').removeprefix('package:')
    if not re.fullmatch(r'/data/app/[\w~./+=-]+/base.apk', apk):
        raise RuntimeError('unexpected install layout')
    if run('shell', 'sha256sum', apk).split()[0] != '29c1d464189abf791a7386e4b32b5d53d7b68bf7ddcd99fc6fc9716244fcd2ca':
        raise RuntimeError('installed build changed')


paths = [Path('out/rd-lab/game.so'), Path('out/rd-preview/sample.bin')]
for path, expected in zip(paths, ['a3a29a431edcb77400cb97c5024f2cc4773714279c47351c299e0a4249ab920c',
                                  '1250b2ec0e146513dc1819b7a3e161425614d77d18c678182b44ee1b5aff633f']):
    with path.open('rb') as stream:
        if hashlib.file_digest(stream, 'sha256').hexdigest() != expected:
            raise RuntimeError(f'unexpected input {path}')
slots = sorted(seed.glob('slot[0-3]'))
mode_file = folder / 'mode.txt'
mode = mode_file.read_text() if mode_file.is_file() else ''
oil = mode.startswith('hud-oil-short ')
expected_slots = {
    'slot1': '57ad12092ebe2e5736f593fafeb44dc77d7aededf088fca8b92ffab89e6d1f96',
    'slot2': 'cdc836b49a6bcc25c5a89d961c34d3d960c3c245fb087de69b2b3ade3f578793',
}
if oil:
    expected_slots = {
        'slot0': '1b408542b778725b01eeabc29141f2d4469baedfa83811eeaf0d685e1b361cca',
        'slot1': '28382e41c1dd21ec76f63df8c50051c1fa4925ab8631bcf8e56fa21003947c6a',
        'slot2': 'cdc836b49a6bcc25c5a89d961c34d3d960c3c245fb087de69b2b3ade3f578793',
        'slot3': '9108a904803864b43970e80467f7819503a56a61325729d8ac3f5a6380643e7d',
    }
if not seed.resolve().is_relative_to(Path('out').resolve()) or {
        slot.name: hashlib.sha256(slot.read_bytes()).hexdigest() for slot in slots
} != expected_slots:
    raise RuntimeError('requires the matching desktop-generated replay slots under out')
if mode.startswith('hud-prison-short '):
    slots = []  # New game in memory. Do not stage the Continue checkpoint.
eligible()
remote = '/data/local/tmp/rd-' + folder.name
run('shell', 'mkdir', '-m', '700', remote)
try:
    run('shell', 'mkdir', remote + '/profile')
    for file in ['run', 'libretro_cpu.so']:
        run('push', str(folder / file), remote + '/' + file)
    for slot in slots:
        run('push', str(slot), remote + '/profile/' + slot.name)
    # Even a normal, unmodified candidate cannot commit an unexpected save.
    if slots:
        run('shell', 'chmod', '400', *(remote + '/profile/' + slot.name for slot in slots))
    run('shell', 'chmod', '500', remote + '/profile')
    run('shell', 'chmod', '700', remote + '/run')
    eligible()
    # Windows adb shell treats a raw 0x1a as EOF. Keep the pipe ASCII and
    # decode into the process, never to an on-device file.
    command = f'cd {remote} && base64 -d | LD_LIBRARY_PATH={remote} ./run ' + ' '.join(str(p.stat().st_size) for p in paths)
    log = folder / 'live.log'
    with log.open('wb') as out, subprocess.Popen([*adb, 'shell', '-T', command],
            stdin=subprocess.PIPE, stdout=out, stderr=subprocess.STDOUT) as proc:
        try:
            with proc.stdin:
                tail = b''
                for path in paths:
                    with path.open('rb') as src:
                        while block := src.read(768*1024):
                            data = tail + block
                            end = len(data) // 3 * 3
                            proc.stdin.write(base64.b64encode(data[:end]))
                            tail = data[end:]
                if tail:
                    proc.stdin.write(base64.b64encode(tail))
            if proc.wait(timeout=360 if mode.startswith('hud-') else 180):
                raise RuntimeError(f'phone test exited {proc.returncode}, see {log}')
        except BrokenPipeError:
            print(f'input closed with adb result {proc.wait(timeout=10)}')
            raise
        finally:
            if proc.poll() is None:
                proc.kill()
                proc.wait()
finally:
    files = ' '.join('profile/' + slot.name for slot in slots)
    run('shell', f'cd {remote} && chmod 700 profile && rm -f run libretro_cpu.so {files} && rmdir profile && cd .. && rmdir {remote} && test ! -e {remote}')
    print('PASS temporary device directory removed')
eligible()
print('PASS installed APK unchanged')

