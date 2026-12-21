"""Check application-level evidence as well as the packets the game received."""
from pathlib import Path
import re
import sys


def require(test, detail):
    if not test:
        raise ValueError(detail)


def read(folder, size, name, frames):
    log = (folder / (name + '.log')).read_text(encoding='utf8', errors='replace')
    require(re.search(rf'^PASS GLES2 frames={frames} ', log, re.M), name + ': incomplete replay')
    require(re.search(r'^SESSION .*recovered=false .*missing=0 errors=0$', log, re.M),
            name + ': check save and audio health')
    w, h = map(int, size.split('x'))
    require((folder / (name + '.bin')).stat().st_size == w*h*4, name + ': framebuffer size')
    return log


def cues(log, pattern):
    return [int(m[1]) for m in re.finditer(
        rf'^STAMP (\d+) \d+ playSound \d+ (?:{pattern})\.ogg$', log, re.M)]


def check(log, name, checkpoint):
    moving, switching = name != 'stand', name != 'walk'
    require('LOAD ' + checkpoint in log.splitlines() and ' writes=0 ' in log, name + ': cold load')
    require('CIN_L02_C01_01_LEWIS.ogg' not in log and 'mus_oilrig_idle.ogg' in log,
            name + ': started wrong scene')
    left, right = [], []
    for match in re.finditer(r'^PAD (\d+) stick=(\d+) fire=(\d+) pressed=(\d+) raw=([0-9a-f]+) sent=([0-9a-f]+)$', log, re.M):
        f, parts, fire, pressed = map(int, match.groups()[:4])
        if f < 2520:
            continue
        require(fire and parts >= 2, name + ': missing controls')
        if 2522 <= f <= 2670:
            require(parts == 3, name + ': lost joystick at ' + str(f))
        if 2552 <= f <= 2720:
            require(pressed == 21, name + ': unintended firing')
        packet = int(match[6], 16)
        for slot, dst in enumerate((left, right)):
            ev = (packet >> (32*slot)) & 0xffffffff
            if ev:
                dst.append((f, ev >> 20, (ev >> 10) & 1023, ev & 1023))
    # Slot zero becomes available to fire again after the thumb lifts.
    stick = [(2520,2,123,379)]
    if moving:
        stick += [(2525,3,123,276), (2597,3,156,281), (2670,1,156,281)]
    else:
        stick += [(2670,1,123,379)]
    require(left == stick + [(2720,2,734,395), (2728,1,734,395)], name + ': left slot changed')
    expected = [(2530,2,734,395),(2552,1,734,395),(2580,2,510,218)]
    if switching:
        expected += [(2590,1,510,218),(2591,2,749,25),(2594,3,702,25),
                     (2599,3,640,25),(2602,1,640,25),(2603,2,510,218)]
    require(right == expected + [(2640,3,530,218),(2645,1,530,218)], name + ': wrong takeover or restore')
    steps = cues(log, r'lvl_foot_step_\d+')
    rifle = cues(log, 'lvl_M16_shoot')
    pistol = cues(log, 'lvl_handgun_silencer')
    change = cues(log, 'sfx_SwitchWeapon')
    require(len([t for t in rifle if 42160 <= t <= 42650]) == 5, name + ': rifle burst')
    if switching:
        require(len(rifle) == 5 and len(change) == len(pistol) == 1 and 43300 < change[0] < 45000 < pistol[0],
                name + ': expected switch and suppressed pistol shot')
    else:
        require(not change and not pistol and rifle[-1] > 45000, name + ': unexpected switch')
    if moving:
        require(len(steps) >= 4 and steps[0] < 43000 and steps[-1] > 43800,
                name + ': no walking across gesture')
    else:
        require(not steps, name + ': unexpected footsteps')
    return steps


def main(folder, size):
    hit = read(folder, size, 'hit', 6000)
    saves = re.findall(r'^SAVE (app/CheckPoint.bin bytes=246 crc=[0-9a-f]{8})$', hit, re.M)
    require(len(saves) == 1 and len(cues(hit,'lvl_M16_shoot')) == 7, 'boarding or save failed')
    require('stick=2 fire=1' in hit and 'CIN_L02_C01_07_LEWIS.ogg' in hit, 'boarding sequence missing')
    steps = {}
    for name in ('switch','walk','stand'):
        steps[name] = check(read(folder, size, name, 2830), name, saves[0])
    a, b = steps['switch'], steps['walk']
    require(len(a) == len(b) and all(abs(x-y) <= 34 for x,y in zip(a,b)), 'step timings diverge by >2 ticks')
    print('PASS', size, saves[0], 'footsteps', {k:len(v) for k,v in steps.items()},
          'switch, aim restoration and pistol shot')


if __name__ == '__main__':
    main(Path(sys.argv[1]), sys.argv[2])
