"""Desktop oil rig: rescue, two timed taps, third floor and failure recovery."""
from pathlib import Path
import argparse
import re

from oil_route import check_contacts, check_journal, encode, turn


rescue = [
    (2640, [(2520,0,2,142,350), (2524,0,3,142,235), (2594,0,1,142,235), *turn(2596,-149,0,15)]),
    (2710, [(2654,1,2,642,345), (2700,1,1,642,345), *turn(2640,63,-4,6)]),
    (2795, [(2718,1,2,642,345), (2782,1,1,642,345), *turn(2710,15,0,3)]),
    (3020, [(2800,1,2,673,30), (2806,1,1,673,30), (2951,0,2,142,350), (2955,0,3,229,293), (3003,0,1,229,293), *turn(2970,-70,5,7)]),
    (3340, [(3110,0,2,142,350), (3114,0,3,142,235), (3330,0,1,142,235), *turn(3020,-305,2,29)]),
    (3470, [(3340,0,2,142,350), (3344,0,3,225,422), (3448,0,1,225,422)]),
    (3640, [(3504,0,2,142,350), (3508,0,3,142,235), (3614,0,1,142,235), *turn(3470,-127,0,13)]),
    (3890, [(3682,0,2,142,350), (3686,0,3,122,235), (3880,0,1,122,235), *turn(3640,-165,-1,16)]),
    (4090, [(3940,0,2,142,350), (3944,0,3,185,248), (4078,0,1,185,248), *turn(3890,160,0,16)]),
    (4170, [(4090,0,2,142,350), (4094,0,3,145,455), (4158,0,1,145,455)]),
    (4260, [(4170,0,2,142,350), (4174,0,3,38,351), (4236,0,1,38,351)]),
    (4460, [(4260,0,2,142,350), (4264,0,3,37,360), (4336,0,3,129,235), (4410,0,1,129,235), *turn(4414,160,0,16)]),
    (4600, [(4470,1,2,642,345), (4500,0,2,142,350), (4504,0,3,226,355), (4543,1,1,642,345), (4590,0,1,226,355), *turn(4460,-25,0,4)]),
    (4910, [(4640,1,2,673,30), (4646,1,1,673,30), *turn(4600,-137,-2,14)]),
    (5010, [(4922,1,2,642,345), (4990,1,1,642,345), *turn(4910,26,4,4)]),
    (5620, [(5010,0,2,142,350), (5014,0,3,250,350), (5040,1,2,673,30), (5046,1,1,673,30), (5094,0,1,250,350), *turn(5400,-111,0,11)]),
    (5780, [(5620,0,2,142,350), (5624,0,3,140,236), (5715,0,1,140,236), *turn(5716,228,0,22)]),
    (5850, [(5780,0,2,142,350), (5784,0,3,40,361), (5835,0,1,40,361)]),
    (5960, [(5858,1,2,642,345), (5890,0,2,142,350), (5894,0,3,247,363), (5934,1,1,642,345), (5950,0,1,247,363), *turn(5850,12,0,3)]),
    (6110, [(5960,0,2,142,350), (5964,0,3,250,344), (6005,1,2,642,345), (6020,0,1,250,344), (6081,1,1,642,345), *turn(5960,-119,2,12)]),
    (6230, [(6150,0,2,142,350), (6154,0,3,201,432), (6204,0,1,201,432), *turn(6110,-135,0,13)]),
    (6790, [(6670,0,2,142,350), (6674,0,3,120,235), (6770,0,1,120,235), *turn(6400,-30,0,4)]),
    (6910, [(6844,0,2,142,350), (6848,0,3,39,348), (6894,0,1,39,348), *turn(6790,248,0,24)]),
    (7010, [(6920,1,2,642,345), (6970,1,1,642,345), *turn(6910,-21,-5,4), *turn(6974,-46,4,5)]),
    (7150, [(7018,1,2,642,345), (7045,0,2,142,350), (7049,0,3,208,441), (7095,1,1,642,345), (7140,0,1,208,441), *turn(7010,-11,-3,3)]),
    (7550, [(7150,1,2,673,30), (7150,0,2,142,350), (7154,0,3,246,392), (7156,1,1,673,30), (7285,0,1,246,392), *turn(7330,-49,0,6)]),
    (7650, [(7575,0,2,142,350), (7579,0,3,39,339), (7626,0,1,39,339), *turn(7550,105,1,10)]),
    (7780, [(7660,1,2,642,345), (7737,1,1,642,345), *turn(7650,-27,-3,4)]),
    (8400, [(7780,1,2,673,30), (7786,1,1,673,30), (8110,0,2,142,350), (8114,0,3,142,235), (8390,0,1,142,235), *turn(7990,-18,0,4)]),
    (8550, [(8400,0,2,142,350), (8404,0,3,151,236), (8501,0,1,151,236), *turn(8508,-140,1,14)]),
    (8800, [(8550,0,2,142,350), (8554,0,3,142,235), (8790,0,1,142,235)]),
    # Tap each prompt at its own position.
    (8880, [(8800,1,2,505,402), (8806,1,1,505,402)]),
    (8970, [(8880,1,2,588,445), (8886,1,1,588,445)]),
    (9040, []),
    (9130, []),
    (9250, []),
    # Enter lift, turn, fire and move out onto the third floor.
    (9640, [(9430,0,2,142,350), (9434,0,3,142,235), (9630,0,1,142,235), *turn(9250,-58,0,7)]),
    (10020, [(9640,0,2,142,350), (9644,0,3,207,247), (9724,0,1,207,247)]),
    (10120, [*turn(10020,-265,0,25)]),
    (10350, [(10133,1,2,642,345), (10197,1,1,642,345), (10215,0,2,142,350), (10219,0,3,142,235), (10321,0,1,142,235), *turn(10120,17,-4,4)]),
]
# Identical inputs until the first prompt. Let the timer expire, then retry.
retry = [step for step in rescue if step[0] <= 8800] + [
    (9700, []),
    (10950, [(9710,0,2,628,202), (9716,0,1,628,202),
             (10600,0,2,142,350), (10604,0,3,142,235), (10674,0,1,142,235)]),
]
routes = {'rescue': rescue, 'retry': retry, 'cold': [(3100, [])]}
checkpoint = 'app/CheckPoint.bin bytes=246 crc='
office = checkpoint + 'ec7a3f93'
lift = checkpoint + '435a346b'
upstairs = checkpoint + '804a89dd'
barklon = [f'CIN_L02_C04_0{i}_BARKLON.ogg' for i in range(1, 4)]
oneil = [f'CIN_L02_C05_0{i}_ONEIL.ogg' for i in range(1, 4)]
door = 'cin_automatic_door.ogg'
ride = ['cin_elevator_START.ogg', 'cin_elevator_LOOP.ogg', 'cin_elevator_STOP.ogg', door]
click = 'sfx_menu_click.ogg'


def check_profiles(source, result, mode):
    check_journal(source, result, 9 if mode == 'cold' else 8, 0 if mode == 'retry' else 1)


def check(log, mode):
    route = routes[mode]
    lines = log.splitlines()
    if not lines or not lines[-1].startswith(f'PASS GLES2 frames={route[-1][0]} '):
        raise ValueError('incomplete replay')
    contacts = check_contacts(log, route)
    seed = 'LOAD ' + (lift if mode == 'cold' else office)
    if {l for l in lines if l.startswith('LOAD app/CheckPoint.bin')} != {seed}:
        raise ValueError('wrong checkpoint')
    saves = {'rescue': ['SAVE ' + lift], 'cold': ['SAVE ' + upstairs], 'retry': []}[mode]
    if [l for l in lines if l.startswith('SAVE ')] != saves:
        raise ValueError('unexpected checkpoint writes')
    generation = 9 if mode == 'cold' else 8
    sessions = [l for l in lines if l.startswith('SESSION ')]
    if len(sessions) != 1 or not re.fullmatch(
            rf'SESSION save={generation} .*writes={len(saves)} recovered=false .*missing=0 errors=0', sessions[0]):
        raise ValueError('save or audio error')

    cues = []
    for line in lines:
        if line.startswith(('LOAD ', 'SAVE ')):
            cues.append(line)
        elif line.startswith('STAMP ') and (' playSound ' in line or ' loadMusic ' in line):
            cues.append(line.split()[-1])
    death = 'cin_MCdeath.ogg'
    if cues.count(death) != int(mode == 'retry'):
        raise ValueError('unexpected death count')
    if mode == 'rescue':
        expected = [seed, *barklon, click, click, 'cin_headbutt.ogg', 'sfx_SwitchWeapon.ogg',
                    *saves, door, *ride, oneil[0]]
    elif mode == 'cold':
        # The game saves once more after the first door opens on a fresh load.
        expected = [seed, door, *saves, *ride, *oneil]
    else:
        expected = [seed, *barklon, 'sfx_knife_cut.ogg', death, 'mus_lose.ogg', click, seed,
                    'mus_oilrig_idle.ogg', 'lvl_foot_step_2.ogg', barklon[0], 'lvl_AK47_shoot_1.ogg']
    events = iter(cues)
    for cue in expected:
        if cue not in events:
            raise ValueError(f'missing or out of order: {cue}')
    print(f'PASS oil {mode}, {contacts} contacts, {len(saves)} checkpoint writes')


if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('mode', choices=routes)
    parser.add_argument('log', type=Path, nargs='?')
    parser.add_argument('--profiles', type=Path, nargs=2, metavar=('SOURCE', 'RESULT'))
    args = parser.parse_args()
    if args.profiles:
        if not args.log:
            parser.error('--profiles requires a replay log')
        check_profiles(*args.profiles, args.mode)
    if args.log:
        check(args.log.read_text(encoding='utf8', errors='replace'), args.mode)
    else:
        # A nonempty stream suppresses default gestures. Both events fall after the cold run.
        print(encode(routes[args.mode]) or '3500,0,2,400,220;3506,0,1,400,220;')

