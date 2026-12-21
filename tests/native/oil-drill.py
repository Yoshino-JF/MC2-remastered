"""Oil rig third-floor turret and drill room, plus two fourth-floor restart paths."""
import argparse
from pathlib import Path
import re

from oil_route import check_contacts, check_journal, encode, turn


turret = [
    (2560, [(2520,1,2,642,345), (2555,1,1,642,345)]),
    (2670, [(2572,1,2,642,345), (2665,1,1,642,345), *turn(2560,16,7,4)]),
    (2850, [(2670,1,2,673,30), (2676,1,1,673,30), (2800,1,2,642,345), (2849,1,1,642,345), *turn(2710,-14,3,4)]),
    (2950, [(2860,1,2,642,345), (2948,1,1,642,345), *turn(2850,-6,7,3)]),
    (3140, [(2950,1,2,673,30), (2956,1,1,673,30), (2990,0,2,142,350), (2994,0,3,142,235), (3138,0,1,142,235), *turn(3010,1,24,6)]),
    # Mount the turret. Fire with one finger and sweep with the other.
    (3200, [(3140,1,2,595,371), (3146,1,1,595,371)]),
    (3280, [(3200,0,2,736,391), (3279,0,1,736,391), *turn(3202,55,-7,24)]),
    (3350, [(3302,1,2,740,391), (3348,1,1,740,391), *turn(3280,-51,0,9)]),
    (3460, [(3384,1,2,740,391), (3443,1,1,740,391), *turn(3350,-118,-2,15)]),
    (3560, [(3477,0,2,740,391), (3558,0,1,740,391), *turn(3460,48,0,8), *turn(3510,63,1,16)]),
    (3670, [(3560,0,2,740,391), (3669,0,1,740,391), *turn(3564,16,-1,7), *turn(3610,-75,0,18)]),
    (3730, [(3670,1,2,740,391), (3729,1,1,740,391)]),
    (3860, [(3754,1,2,740,391), (3825,1,1,740,391), *turn(3730,57,2,9)]),
    (4040, [(3890,1,2,740,391), (4008,1,1,740,391)]),
    # Dismount, climb the right stairs and go through the upper door.
    (4240, [(4040,1,2,596,375), (4046,1,1,596,375), (4100,0,2,142,350), (4104,0,3,95,236), (4238,0,1,95,236)]),
    (4520, [(4240,0,2,142,350), (4244,0,3,165,236), (4518,0,1,165,236)]),
    (4880, [(4520,0,2,142,350), (4524,0,3,232,302), (4620,0,1,232,302), (4626,0,2,142,350), (4630,0,3,142,235), (4878,0,1,142,235)]),
    (5020, [(4880,0,2,142,350), (4884,0,3,246,329), (4916,0,1,246,329), (4920,0,2,142,350), (4924,0,3,142,235), (5019,0,1,142,235)]),
    (5210, [(5020,0,2,142,350), (5024,0,3,35,348), (5160,0,1,35,348), *turn(5164,-17,1,5)]),
    (5320, [(5210,0,2,142,350), (5214,0,3,142,235), (5318,0,1,142,235), *turn(5270,-125,0,14)]),
    (5480, [(5320,0,2,142,350), (5324,0,3,142,235), (5380,0,1,142,235), (5420,0,2,142,350), (5424,0,3,142,235), (5478,0,1,142,235), *turn(5384,140,0,15)]),
    (5670, [(5480,0,2,142,350), (5484,0,3,142,235), (5650,0,1,142,235), *turn(5620,109,0,13)]),
]
drill = [
    (2580, [(2520,0,2,142,350), (2524,0,3,142,235), (2578,0,1,142,235)]),
    (2810, [(2580,0,2,142,350), (2584,0,3,142,235), (2722,0,1,142,235), (2762,0,2,142,350), (2766,0,3,142,235), (2809,0,1,142,235), *turn(2726,140,0,15)]),
    (3250, [(2830,0,2,142,350), (2834,0,3,142,235), (3043,0,1,142,235), *turn(2810,25,0,5)]),
    (3630, [(3260,0,2,142,350), (3264,0,3,160,236), (3353,0,1,160,236), *turn(3356,132,0,13)]),
    (3830, [(3630,0,2,142,350), (3634,0,3,37,328), (3672,0,1,37,328), (3680,0,2,142,350), (3684,0,3,142,235), (3828,0,1,142,235)]),
    (4040, [(3830,0,2,142,350), (3834,0,3,244,366), (3992,0,1,244,366), *turn(4000,32,12,6)]),
    (4200, [(4040,0,2,142,350), (4044,0,3,177,236), (4107,0,1,177,236), *turn(4110,-137,15,14)]),
    (4630, []),
    # Use the contextual action at the wall, then crouch behind the doorway.
    (5130, [(4630,1,2,594,386), (4636,1,1,594,386)]),
    (5360, [(5130,0,2,142,350), (5134,0,3,236,422), (5162,0,1,236,422), (5180,1,2,35,445), (5186,1,1,35,445)]),
    (5700, [(5360,0,2,142,350), (5364,0,3,142,235), (5480,0,1,142,235), (5488,0,2,142,350), (5492,0,3,145,450), (5612,0,1,145,450), (5650,1,2,732,421), (5656,1,1,732,421)]),
    (5790, [*turn(5700,-62,0,8)]),
    (5920, [(5828,1,2,642,345), (5871,1,1,642,345), *turn(5790,-103,-7,11)]),
    (5990, [(5940,1,2,642,345), (5988,1,1,642,345), *turn(5920,51,1,7)]),
    (6180, [(6000,1,2,642,345), (6066,1,1,642,345), (6080,1,2,673,30), (6086,1,1,673,30), *turn(5990,-12,7,4)]),
    (6470, []),
    (6680, [(6470,0,2,142,350), (6474,0,3,122,235), (6640,0,1,122,235), *turn(6642,65,16,9)]),
    (6730, [*turn(6680,56,8,7)]),
    (6810, [(6752,1,2,642,345), (6808,1,1,642,345), *turn(6730,71,-26,10)]),
    (6990, [(6822,1,2,642,345), (6910,1,1,642,345), (6866,0,2,142,350), (6870,0,3,240,387), (6988,0,1,240,387), *turn(6810,-17,11,5)]),
    (7330, [(6990,1,2,673,30), (6996,1,1,673,30), (7190,0,2,142,350), (7194,0,3,41,326), (7328,0,1,41,326), *turn(7260,-58,22,8)]),
    (7410, [(7338,1,2,642,345), (7409,1,1,642,345), *turn(7330,6,1,3)]),
    (7650, [(7425,1,2,642,345), (7509,1,1,642,345), (7460,0,2,142,350), (7464,0,3,248,357), (7590,0,1,248,357), (7530,1,2,673,30), (7536,1,1,673,30), *turn(7410,-14,18,6)]),
    (7890, [(7760,0,2,142,350), (7764,0,3,40,349), (7884,0,1,40,349), *turn(7650,76,-30,11)]),
    (7990, [(7906,1,2,642,345), (7989,1,1,642,345), *turn(7890,-25,-25,6)]),
    (8110, [(8002,1,2,642,345), (8075,1,1,642,345), *turn(7990,-1,14,4), *turn(8080,-62,59,10)]),
    (8320, [(8200,1,2,642,345), (8297,1,1,642,345), *turn(8300,56,-43,8)]),
    (8690, []),
    (8820, [(8710,1,2,642,345), (8790,1,1,642,345), (8760,0,2,142,350), (8764,0,3,240,407), (8818,0,1,240,407), *turn(8690,39,-32,8)]),
    (9240, [(8820,0,2,142,350), (8824,0,3,215,432), (8970,0,1,215,432), (8840,1,2,673,30), (8846,1,1,673,30), *turn(8980,-69,13,9)]),
    (9360, [(9270,1,2,642,345), (9345,1,1,642,345), *turn(9240,-91,-29,13)]),
    (9820, [(9360,0,2,142,350), (9364,0,3,40,378), (9520,0,1,40,378), (9390,1,2,673,30), (9396,1,1,673,30), *turn(9540,131,1,15)]),
    (10190, [(10000,0,2,142,350), (10004,0,3,215,260), (10146,0,1,215,260), *turn(10150,-91,0,12)]),
    (10270, [(10190,0,2,142,350), (10194,0,3,248,349), (10260,0,1,248,349), *turn(10234,-20,0,5)]),
    (10380, [(10290,1,2,642,345), (10376,1,1,642,345), *turn(10270,-54,-4,8)]),
    (10670, [(10380,1,2,673,30), (10386,1,1,673,30), (10500,0,2,142,350), (10504,0,3,35,362), (10660,0,1,35,362), *turn(10400,161,13,17)]),
    (10790, [(10670,1,2,642,345), (10743,1,1,642,345)]),
    (11000, [(10802,1,2,642,345), (10884,1,1,642,345), (10880,0,2,142,350), (10884,0,3,40,344), (10968,0,1,40,344), *turn(10790,12,0,4)]),
    (11230, [(11000,1,2,673,30), (11006,1,1,673,30), (11030,0,2,142,350), (11034,0,3,118,235), (11228,0,1,118,235), *turn(11188,-95,24,12)]),
    # After the radio call, stand up and return to the elevator.
    (11550, [(11230,1,2,35,445), (11236,1,1,35,445), (11302,0,2,142,350), (11306,0,3,148,236), (11420,0,1,148,236), *turn(11245,-200,-18,22)]),
    (11710, [(11550,0,2,142,350), (11554,0,3,45,413), (11610,0,1,45,413), (11616,0,2,142,350), (11620,0,3,44,324), (11708,0,1,44,324)]),
    (11930, [(11710,0,2,142,350), (11714,0,3,164,236), (11778,0,1,164,236), (11830,0,2,142,350), (11834,0,3,142,235), (11928,0,1,142,235), *turn(11782,160,0,19)]),
    (12170, [(11970,0,2,142,350), (11974,0,3,142,235), (12112,0,1,142,235), *turn(11930,-155,-6,15), *turn(12120,143,0,15)]),
    (12440, [(12170,0,2,142,350), (12174,0,3,35,342), (12238,0,1,35,342), (12242,0,2,142,350), (12246,0,3,149,235), (12396,0,1,149,235)]),
    (12860, []),
    (13480, []),
    # Confirm control after the floor transition.
    (13720, [(13528,0,2,142,350), (13532,0,3,142,235), (13612,0,1,142,235), *turn(13480,-112,0,14)]),
    (13820, [*turn(13720,-214,0,22)]),
    (13940, [*turn(13820,-141,0,16)]),
]
restart = [
    (2730, [(2560,0,2,142,350), (2564,0,3,142,235), (2660,0,1,142,235), *turn(2510,132,0,16)]),
]
routes = {'turret': turret, 'drill': drill, 'fourth': restart, 'between': restart}
generations = {'turret': 9, 'drill': 11, 'fourth': 13, 'between': 12}
lift = '246 crc=435a346b'
arrival = '246 crc=804a89dd'
hall = '246 crc=868c85ba'
between = '174 crc=51d3888a'
fourth = '246 crc=757c2b46'
load = 'LOAD app/CheckPoint.bin bytes='
save = 'SAVE app/CheckPoint.bin bytes='
switch = 'sfx_SwitchWeapon.ogg'
gun = 'lvl_minigun_shoot.ogg'
fan = 'cin_M7_fan_loop.ogg'
blast = 'cin_wall_explosion.ogg'
ammo = 'sfx_ammo_pickup.ogg'
walk = ['lvl_foot_step_2.ogg', 'lvl_foot_step_3.ogg', ammo, 'lvl_foot_step_4.ogg']
sequences = {
    'turret': [load+lift, save+arrival, 'cin_elevator_STOP.ogg', 'CIN_L02_C05_03_ONEIL.ogg',
               switch, gun, 'cin_dazzle.ogg', 'sfx_flashbang.ogg', gun, 'CIN_L02_C05_04_LEWIS.ogg',
               switch, save+hall, fan],
    'drill': [load+hall, fan, 'CIN_L02_C06_01_LEWIS.ogg', blast, 'CIN_L02_C06_02_LEWIS.ogg',
              'cin_c4_plant.ogg', blast, 'CIN_L02_C06_03_ONEIL.ogg', 'CIN_L02_C07_01_ONEIL.ogg',
              save+between, load+between, save+fourth, ammo, 'lvl_foot_step_2.ogg'],
    'fourth': [load+fourth, ammo, *walk],
    'between': [load+between, ammo, *walk],
}


def check(log, mode, profiles=None):
    route = routes[mode]
    lines = log.splitlines()
    if not lines or not lines[-1].startswith(f'PASS GLES2 frames={route[-1][0]} '):
        raise ValueError('incomplete replay')
    count = check_contacts(log, route)
    seq = sequences[mode]
    # Multiple reads of a checkpoint are normal. Only allow the seed until the first
    # write and the newly committed checkpoint thereafter.
    current = seq[0]
    saves = []
    cues = []
    for line in lines:
        if line.startswith('LOAD app/CheckPoint.bin'):
            if line != current:
                raise ValueError(f'unexpected load: {line}')
            cues.append(line)
        elif line.startswith('SAVE '):
            current = line.replace('SAVE ', 'LOAD ', 1)
            saves.append(line)
            cues.append(line)
        elif line.startswith('STAMP ') and ' playSound ' in line:
            cues.append(line.split()[-1])
    if saves != [s for s in seq if s.startswith(save)] or 'cin_MCdeath.ogg' in cues:
        raise ValueError('unexpected save or death')
    if mode == 'turret':
        # Ten shots before mounting belong to the encounter, not this burst.
        mounts = [i for i, sound in enumerate(cues) if sound == switch]
        if len(mounts) != 2 or cues[mounts[0]:mounts[1]].count(gun) != 130:
            raise ValueError('turret burst changed')
    events = iter(cues)
    for cue in seq:
        if cue not in events:
            raise ValueError(f'missing or out of order: {cue}')
    seed = generations[mode]
    sessions = [l for l in lines if l.startswith('SESSION ')]
    if len(sessions) != 1 or not re.fullmatch(
            rf'SESSION save={seed} reads=\d+ writes={len(saves)} recovered=false .*missing=0 errors=0', sessions[0]):
        raise ValueError('save or audio error')
    if profiles:
        check_journal(*profiles, seed, len(saves))
    print(f'PASS oil {mode}, {count} contacts, saves {seed} -> {seed + len(saves)}')


if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('mode', choices=routes)
    parser.add_argument('log', type=Path, nargs='?')
    parser.add_argument('--profiles', nargs=2, type=Path, metavar=('SOURCE', 'RESULT'))
    args = parser.parse_args()
    if args.log:
        check(args.log.read_text(encoding='utf8', errors='replace'), args.mode, args.profiles)
    elif args.profiles:
        parser.error('--profiles requires a replay log')
    else:
        print(encode(routes[args.mode]))

