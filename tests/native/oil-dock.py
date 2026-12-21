"""Desktop touch routes from the oil rig pier through the mission results."""
import argparse
from pathlib import Path
import re

from oil_route import check_contacts, check_journal, encode, turn


# Keep the mini-gun cool between bursts. The sustained bursts also exercise
# the overheat sound and simultaneous firing and aiming on separate contacts.
dock = [
    (2630, [(2530,0,2,142,350), (2534,0,3,142,235), (2560,0,1,142,235)]),
    (2800, [(2649,0,2,142,350), (2653,0,3,142,235), (2791,0,1,142,235), *turn(2630,-22,0,5)]),
    (2980, [(2800,1,2,592,380), (2808,1,1,592,380)]),
    (3070, [(3001,1,2,741,392), (3065,1,1,741,392), *turn(2980,-53,-11,9)]),
    (3160, [(3087,1,2,741,392), (3156,1,1,741,392), *turn(3070,36,-3,7)]),
    (3270, [(3175,1,2,741,392), (3258,1,1,741,392), *turn(3160,-31,-3,6)]),
    (3350, [(3294,1,2,741,392), (3347,1,1,741,392), *turn(3270,76,0,11)]),
    (3470, [(3376,1,2,741,392), (3468,1,1,741,392), *turn(3350,83,0,12)]),
    (3570, [(3479,1,2,741,392), (3566,1,1,741,392), *turn(3470,11,4,4)]),
    (3710, [*turn(3570,-64,0,10)]),
    (3850, [(3720,1,2,741,392), (3825,1,1,741,392), *turn(3710,0,-7,4)]),
    (3970, [(3870,1,2,741,392), (3966,1,1,741,392), *turn(3850,-65,0,9)]),
    (4080, [(3994,1,2,741,392), (4068,1,1,741,392), *turn(3970,85,7,11)]),
    (4200, [(4135,1,2,741,392), (4187,1,1,741,392), *turn(4080,-161,8,24)]),
    (4440, [*turn(4200,74,0,12)]),
    (4570, [(4463,1,2,741,392), (4555,1,1,741,392), *turn(4440,-58,-9,10)]),
    (4780, [(4589,1,2,741,392), (4769,1,1,741,392), *turn(4570,48,-6,8)]),
    (5020, [(4812,1,2,741,392), (5003,1,1,741,392), *turn(4780,78,13,14)]),
    (5300, [(5040,1,2,741,392), (5198,1,1,741,392), (5224,1,2,27,20), (5232,1,1,27,20), *turn(5020,45,-2,9)]),
    (5620, [(5300,1,2,690,93), (5307,1,1,690,93), (5396,1,2,741,392), (5593,1,1,741,392), *turn(5365,-103,0,14)]),
    (5820, [(5632,1,2,741,392), (5811,1,1,741,392), *turn(5620,8,-9,4)]),
    (6060, [(5820,0,2,741,392), (6045,0,1,741,392), *turn(5826,93,2,17), *turn(5942,-72,0,15)]),
    (6200, [(6100,1,2,741,392), (6160,1,1,741,392), *turn(6060,-137,8,18)]),
    (6420, [(6200,0,2,741,392), (6411,0,1,741,392), *turn(6204,37,-15,7), *turn(6268,66,6,28)]),
    (6640, [(6420,1,2,594,383), (6429,1,1,594,383), (6475,1,2,35,449), (6482,1,1,35,449), (6486,0,2,142,350), (6490,0,3,42,348), (6564,0,1,42,348)]),
    (7450, []),
    (7900, [(7505,0,2,142,350), (7509,0,3,207,421), (7591,0,1,207,421), *turn(7450,-165,0,16)]),
    (8180, [(7900,1,2,35,447), (7906,1,1,35,447), (7915,0,2,142,350), (7919,0,3,142,235), (8112,0,1,142,235)]),
    (8420, [(8210,0,2,142,350), (8214,0,3,161,235), (8349,0,1,161,235), *turn(8180,75,0,9)]),
    (8640, [(8475,0,2,142,350), (8479,0,3,142,235), (8624,0,1,142,235), *turn(8420,-181,0,20)]),
    (9140, [(8685,0,2,142,350), (8689,0,3,142,235), (8917,0,1,142,235), *turn(8640,-120,0,14)]),
    (9400, [(9140,1,2,37,447), (9148,1,1,37,447), (9208,0,2,142,350), (9212,0,3,43,352), (9322,0,1,43,352), *turn(9166,-111,0,15)]),
    (9800, [(9400,0,2,142,350), (9404,0,3,142,451), (9504,0,1,142,451), (9517,0,2,142,350), (9521,0,3,43,342), (9603,0,1,43,342), *turn(9610,-30,0,6)]),
    (9970, [(9800,1,2,34,443), (9807,1,1,34,443), (9824,0,2,142,350), (9828,0,3,159,235), (9883,0,1,159,235), (9897,1,2,592,382), (9905,1,1,592,382)]),
    (10060, [(9994,1,2,741,392), (10048,1,1,741,392), *turn(9970,70,-6,11)]),
    (10290, [(10060,0,2,741,392), (10283,0,1,741,392), *turn(10065,-102,-1,30), *turn(10168,120,2,45)]),
    (10370, [*turn(10290,-122,0,12)]),
    (10500, [(10391,1,2,741,392), (10496,1,1,741,392), *turn(10370,54,-13,10)]),
    (10950, [(10500,0,2,741,392), (10910,0,1,741,392), *turn(10535,-54,4,35), *turn(10640,130,0,63), *turn(10807,-119,0,45)]),
    (11250, [(10964,1,2,741,392), (11123,1,1,741,392), *turn(10950,-32,-6,6)]),
    (11660, [(11285,1,2,741,392), (11612,1,1,741,392), *turn(11250,90,0,12)]),
    (12060, [(11660,0,2,741,392), (11960,0,1,741,392), *turn(11668,-65,-1,30), *turn(11780,122,0,64)]),
    (12640, [(12086,1,2,741,392), (12468,1,1,741,392), *turn(12060,-82,1,12)]),
    (13230, [(12640,1,2,741,392), (13088,1,1,741,392)]),
    (14100, [(13242,1,2,741,392), (13981,1,1,741,392), *turn(13230,6,6,3)]),
    (14320, []),
    (14580, [(14342,1,2,741,392), (14551,1,1,741,392), *turn(14320,68,-9,10)]),
    (15030, [(14580,1,2,596,390), (14588,1,1,596,390), (14635,0,2,142,350), (14639,0,3,143,453), (14724,0,1,143,453), *turn(14728,199,0,20)]),
    (15280, [(15089,0,2,142,350), (15093,0,3,142,235), (15187,0,1,142,235), *turn(15030,-240,0,24)]),
    (15520, [(15323,0,2,142,350), (15327,0,3,238,339), (15371,0,1,238,339), (15396,1,2,595,387), (15405,1,1,595,387), *turn(15280,103,0,12)]),
    (15720, [(15542,0,2,142,350), (15546,0,3,142,235), (15589,0,1,142,235), (15608,1,2,592,387), (15616,1,1,592,387), *turn(15520,-51,0,8)]),
    (15900, [(15727,1,2,741,392), (15894,1,1,741,392), *turn(15720,1,-4,2)]),
    (16400, [(15914,1,2,741,392), (16367,1,1,741,392), *turn(15900,1,11,4)]),
    (16750, [(16422,1,2,741,392), (16699,1,1,741,392), *turn(16400,0,-14,5)]),
    (17080, []),
    (17115, [*turn(17080,0,-13,3)]),
    (17205, [(17115,0,2,741,392), (17197,0,1,741,392), *turn(17117,50,-10,28)]),
    (17400, []),
    (17440, []),
    (17590, [(17440,0,2,741,392), (17587,0,1,741,392), *turn(17444,39,0,10), *turn(17487,-94,-1,47)]),
    (17850, [(17590,0,2,741,392), (17784,0,1,741,392), *turn(17594,64,0,38)]),
    (18030, [(17850,0,2,741,392), (18015,0,1,741,392), *turn(17851,19,-2,5), *turn(17884,-131,0,61)]),
    (18250, [(18030,0,2,741,392), (18228,0,1,741,392), *turn(18031,151,3,75)]),
    (18310, [*turn(18250,-48,-6,10)]),
    (18400, [(18310,0,2,741,392), (18397,0,1,741,392), *turn(18321,61,-1,38)]),
    (18630, [*turn(18400,-93,0,14)]),
    (18760, [(18630,0,2,741,392), (18742,0,1,741,392), *turn(18635,89,-2,41)]),
    (18860, [(18776,0,2,741,392), (18857,0,1,741,392), *turn(18760,-41,2,7), *turn(18786,62,1,35)]),
    (18930, [*turn(18860,-93,0,13)]),
    (18965, []),
    (19100, []),
    (19250, [(19100,0,2,741,392), (19245,0,1,741,392), *turn(19135,-48,0,30)]),
    (19390, [(19250,0,2,741,392), (19373,0,1,741,392), *turn(19252,101,5,60)]),
    (19465, []),
    (19585, [(19483,0,2,741,392), (19579,0,1,741,392), *turn(19465,-28,-5,8), *turn(19497,47,-2,39)]),
    (19755, [(19615,0,2,741,392), (19753,0,1,741,392), *turn(19585,-94,5,16), *turn(19657,83,0,44)]),
    (19950, [*turn(19755,-87,-3,9)]),
    (20055, [(19961,0,2,741,392), (20052,0,1,741,392), *turn(19950,-13,-4,5), *turn(19970,60,0,35)]),
    (20190, [*turn(20055,-64,4,9)]),
    (20242, []),
    (20365, [(20253,0,2,741,392), (20348,0,1,741,392), *turn(20242,-13,-6,5), *turn(20262,60,0,35)]),
    (20440, [*turn(20365,-44,0,6)]),
    (20640, [(20440,0,2,741,392), (20548,0,1,741,392), *turn(20450,60,0,35)]),
    (20900, [*turn(20640,-107,2,15)]),
    (22900, []),
    (24450, []),
]
cross = dock + [
    (27600, [(24450,1,2,708,431), (24457,1,1,708,431)]),
    (32000, [(27600,1,2,719,435), (27608,1,1,719,435)]),
]
# Use identical inputs during the intro to compare both cold resumes.
cold = [(5800, [(2530,0,2,142,350), (2534,0,3,142,235), (2560,0,1,142,235)])]
routes = {'dock': dock, 'cross': cross, 'cold-win': cold, 'cold-cross': cold}


old_save = 'app/SaveGame.bin bytes=625 crc=020c4560'
intermediate = 'app/SaveGame.bin bytes=625 crc=cb78d71e'
won = 'app/SaveGame.bin bytes=625 crc=dbb7267b'
pier = 'app/CheckPoint.bin bytes=246 crc=71e85408'
next_mission = 'app/CheckPoint.bin bytes=174 crc=63f9de04'
convoy = 'app/CheckPoint.bin bytes=166 crc=5de443f4'


def initial(save, checkpoint):
    return ['LOAD '+save, 'LOAD '+checkpoint]*2 + ['LOAD '+checkpoint]


# Two campaign updates and one checkpoint at the same clock tick are
# persisted together as one journal generation.
settlement = initial(old_save, pier) + [
    'LOAD '+old_save, 'SAVE '+intermediate, 'LOAD '+intermediate, 'SAVE '+won,
    'LOAD '+pier, 'SAVE '+next_mission,
]
evacuation = [
    'mus_oilrig_idle.ogg', 'mus_oilrig_action_high.ogg', 'CIN_L02_C11_01_LEWIS.ogg',
    'sfx_SwitchWeapon.ogg', 'CIN_L02_C11_02_ONEIL.ogg', 'lvl_minigun_shoot.ogg',
    'CIN_L02_C11_03_LEWIS.ogg', 'sfx_menu_click.ogg', 'cin_small_explo.ogg',
    'cin_weapon_overheat.ogg', 'cin_weapon_overheat.ogg', 'cin_small_explo.ogg',
    'CIN_L02_C12_00_LEWIS.ogg', 'CIN_L02_C12_01_GHAZI.ogg', 'CIN_L02_C12_02_LEWIS1.ogg',
    'CIN_L02_C12_02_LEWIS2.ogg', 'CIN_L02_C12_02_LEWIS3.ogg', 'CIN_L02_C12_03_GHAZI.ogg',
    'CIN_L02_C12_04_GHAZI.ogg', 'CIN_L02_C12_05_LEWIS.ogg', 'mus_win.ogg',
    'SAVE '+intermediate, 'SAVE '+won, 'SAVE '+next_mission,
]
intro = [
    'mus_convoy_idle.ogg', 'lvl_humvee_low.ogg', 'CIN_L03_C01_01_STARKS.ogg',
    'CIN_L03_C01_02_AZIMI.ogg', 'CIN_L03_C01_02_AZIMI2.ogg', 'CIN_L03_C01_03_ROLLINS.ogg',
    'CIN_L03_C01_04_MCCARTHY.ogg', 'CIN_L03_C01_05_STARKS.ogg',
    'CIN_L03_C01_06_ROLLINS.ogg', 'CIN_L03_C01_07_ROLLINS.ogg',
    'CIN_L03_C01_07_ROLLINS2.ogg', 'CIN_L03_C01_08_MCCARTHY.ogg',
    'CIN_L03_C01_09_STARKS.ogg',
]
cases = {
    'dock': (18, 1, settlement, evacuation),
    'cross': (18, 2, settlement + ['LOAD '+won, 'LOAD '+next_mission, 'SAVE '+convoy],
              evacuation + ['sfx_menu_click.ogg', 'SAVE '+convoy, 'sfx_menu_click.ogg'] + intro),
    'cold-win': (19, 0, initial(won, next_mission), intro + ['lvl_shotgun_clip.ogg']),
    'cold-cross': (20, 0, initial(won, convoy), intro + ['lvl_shotgun_clip.ogg']),
}


def check(log, mode, profiles=None):
    route = routes[mode]
    seed, writes, files, required = cases[mode]
    lines = log.splitlines()
    if not lines or not lines[-1].startswith(f'PASS GLES2 frames={route[-1][0]} '):
        raise ValueError('incomplete replay')
    contacts = check_contacts(log, route)
    sessions = [line for line in lines if line.startswith('SESSION ')]
    reads = sum(op.startswith('LOAD ') for op in files)
    if len(sessions) != 1 or not re.fullmatch(
            rf'SESSION save={seed} reads={reads} writes={writes} recovered=false .*missing=0 errors=0',
            sessions[0]):
        raise ValueError('unexpected journal or audio session')
    if [line for line in lines if line.startswith(('LOAD ', 'SAVE '))] != files:
        raise ValueError('unexpected checkpoint or save sequence')
    cues = []
    for line in lines:
        if line.startswith('SAVE '):
            cues.append(line)
        elif line.startswith('STAMP ') and (' playSound ' in line or ' loadMusic ' in line):
            cues.append(line.split()[-1])
    if 'mus_lose.ogg' in cues or 'cin_MCdeath.ogg' in cues:
        raise ValueError('unexpected failure')
    events = iter(cues)
    for cue in required:
        if cue not in events:
            raise ValueError(f'missing or out of order: {cue}')
    if profiles:
        check_journal(*profiles, seed, writes)
    print(f'PASS oil {mode}, {contacts} contacts, journal {seed} -> {seed + writes}')


if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('mode', choices=routes)
    parser.add_argument('log', nargs='?', type=Path)
    parser.add_argument('--profiles', type=Path, nargs=2, metavar=('SOURCE', 'RESULT'))
    args = parser.parse_args()
    if args.log:
        check(args.log.read_text(encoding='utf8', errors='replace'), args.mode, args.profiles)
    elif args.profiles:
        parser.error('--profiles requires a replay log')
    else:
        print(encode(routes[args.mode]))

