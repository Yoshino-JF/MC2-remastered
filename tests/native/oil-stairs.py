"""Replay the desktop platform save through A1. No guest-memory changes."""
from pathlib import Path
import re
import sys


from oil_route import check_contacts, encode, turn


# Segment end followed by recorded contacts, ordered by frame and guest slot.
segments = [
    (2650, [(2520,0,2,142,350), (2525,0,3,142,235), (2597,0,3,180,240)]),
    (2715, [(2650,0,3,142,235), *turn(2650,138,0,16)]),
    (2840, [*turn(2715,212,-46,18)]),
    (2880, [(2840,0,1,142,235), *turn(2840,117,110,14)]),
    (2940, [*turn(2880,235,-47,20)]),
    (3070, [(2966,0,2,142,350), (2970,0,3,142,235), (3066,0,1,142,235), *turn(2940,103,-44,12)]),
    (3210, [(3105,0,2,142,350), (3109,0,3,142,235), (3190,0,1,142,235), *turn(3070,-159,15,16)]),
    (3260, [*turn(3210,155,12,16)]),
    (3410, [(3310,0,2,142,350), (3314,0,3,142,235), (3400,0,1,142,235), *turn(3260,-240,0,22)]),
    (3550, [(3440,0,2,142,350), (3444,0,3,142,235), (3538,0,1,142,235), *turn(3410,-126,-3,12)]),
    (3620, [*turn(3550,-165,10,16)]),
    (3690, [*turn(3620,-144,0,14)]),
    (3850, [(3710,0,2,142,350), (3714,0,3,142,235), (3842,0,1,142,235), *turn(3690,46,-5,7)]),
    (3960, [(3850,0,2,142,350), (3854,0,3,241,340), (3880,0,1,241,340), *turn(3880,-122,0,14)]),
    (4160, [(4002,0,2,142,350), (4006,0,3,142,235), (4145,0,1,142,235), *turn(3960,-201,0,19)]),
    (4330, [(4160,0,2,142,350), (4164,0,3,35,340), (4210,0,3,142,235), (4315,0,1,142,235)]),
    (4530, []),
    (4730, [(4553,0,2,142,350), (4557,0,3,142,235), (4720,0,1,142,235), *turn(4530,-63,23,9)]),
    (4860, [(4730,0,2,142,350), (4735,0,3,235,360), (4767,0,3,147,235), (4840,0,1,147,235), *turn(4810,142,-25,16)]),
    (5010, [(4860,0,2,142,350), (4864,0,3,118,230), (4995,0,1,118,230)]),
    (5135, [(5010,0,2,142,350), (5014,0,3,142,235), (5100,0,1,142,235), *turn(5090,128,20,14)]),
    (5210, [*turn(5135,137,0,16)]),
    (5350, [(5230,1,2,642,345), (5268,1,1,642,345), (5280,0,2,142,350), (5284,0,3,142,235), (5335,0,1,142,235), *turn(5210,-42,-26,6)]),
    (5410, [*turn(5350,-167,50,16)]),
    (5520, [(5432,0,2,142,350), (5436,0,3,142,235), (5485,0,1,142,235), *turn(5410,-54,-80,9)]),
    (5730, [*turn(5520,46,-23,8)]),
    (5890, [(5730,1,2,406,150), (5736,1,1,406,150), (5770,0,2,142,350), (5774,0,3,36,350), (5818,0,1,36,350), *turn(5820,-67,135,15)]),
    (5990, [(5890,0,2,142,350), (5894,0,3,142,458), (5930,0,1,142,458), *turn(5933,146,-96,16)]),
    (6100, [(5990,0,2,142,350), (5994,0,3,142,235), (6030,0,1,142,235), *turn(6032,-113,-64,12)]),
    (6320, [(6110,1,2,642,345), (6116,1,1,642,345), (6150,0,2,142,350), (6154,0,3,142,235), (6190,0,1,142,235)]),
    (6490, [(6368,0,2,142,350), (6372,0,3,142,235), (6470,0,1,142,235), *turn(6320,225,31,21)]),
    (6600, [*turn(6490,-220,-15,21)]),
]


# Same platform route up to the guard. Cross A1 to A2, then A3 and the lift.
# Retain the original detours and pacing because patrols and damage depend on them.
lift = [s for s in segments if s[0]<=5350] + [
    (5580, [(5382,0,2,142,350), (5386,0,3,142,235), (5569,0,1,142,235), *turn(5350,105,30,12)]),
    (5750, [(5580,0,2,142,350), (5584,0,3,250,313), (5618,0,3,142,235), (5742,0,1,142,235), *turn(5620,-14,31,6)]),
    (5910, [(5785,0,2,142,350), (5789,0,3,142,235), (5900,0,1,142,235), *turn(5750,-154,-12,15)]),
    (6080, [(5934,0,2,142,350), (5938,0,3,142,235), (6070,0,1,142,235), *turn(5910,-75,-20,9)]),
    (6290, [(6100,0,2,142,350), (6104,0,3,142,235), (6280,0,1,142,235), *turn(6080,60,1,7)]),
    (6480, [(6326,0,2,142,350), (6330,0,3,128,234), (6470,0,1,128,234), *turn(6290,-128,0,13)]),
    (6650, [(6522,0,2,142,350), (6526,0,3,114,239), (6638,0,1,114,239), *turn(6480,-156,14,17)]),
    (6860, [(6650,0,2,142,350), (6654,0,3,193,451), (6702,0,3,243,340), (6850,0,1,243,340), *turn(6650,153,-6,15)]),
    (7060, [(6860,0,2,142,350), (6864,0,3,34,351), (6954,0,3,142,235), (7050,0,1,142,235)]),
    (7410, [(7060,0,2,142,350), (7064,0,3,142,456), (7156,0,3,35,350), (7284,0,3,142,235), (7400,0,1,142,235)]),
    (7750, [(7410,0,2,142,350), (7414,0,3,34,320), (7490,0,3,142,235), (7740,0,1,142,235)]),
    (8080, [(7750,0,2,142,350), (7754,0,3,140,458), (7822,0,3,34,350), (7927,0,3,142,235), (8070,0,1,142,235)]),
    (8370, [(8080,0,2,142,350), (8084,0,3,142,235), (8350,0,1,142,235)]),
    (8590, [(8408,0,2,142,350), (8412,0,3,148,237), (8580,0,1,148,237), *turn(8370,164,-6,16)]),
    (8820, [(8630,0,2,142,350), (8634,0,3,107,241), (8810,0,1,107,241), *turn(8590,-168,0,16)]),
    (9080, [(8860,0,2,142,350), (8864,0,3,142,235), (9070,0,1,142,235), *turn(8820,159,-6,16)]),
    (9210, [(9080,0,2,142,350), (9084,0,3,218,421), (9193,0,1,218,421)]),
    (9350, [(9248,0,2,142,350), (9252,0,3,93,245), (9340,0,1,93,245), *turn(9210,-142,4,15)]),
    (9500, [(9350,0,2,142,350), (9354,0,3,230,405), (9408,0,3,136,235), (9490,0,1,136,235)]),
    (9750, [(9538,0,2,142,350), (9542,0,3,142,235), (9740,0,1,142,235), *turn(9500,144,0,15)]),
    (9870, [(9788,0,2,142,350), (9792,0,3,169,238), (9855,0,1,169,238), *turn(9750,155,0,15)]),
    (10030, [(9870,1,2,599,394), (9876,1,1,599,394)]),
    (10115, [(10030,1,2,642,345), (10094,1,1,642,345)]),
    (10350, [(10115,1,2,642,345), (10115,0,2,142,350), (10119,0,3,160,460), (10133,1,1,642,345), (10174,0,3,247,348), (10230,0,1,247,348)]),
    (10520, [(10421,0,2,142,350), (10425,0,3,34,336), (10511,0,1,34,336)]),
    (10620, [(10538,1,2,642,345), (10618,1,1,642,345), *turn(10520,69,-7,7)]),
    (10950, [(10645,0,2,142,350), (10649,0,3,142,235), (10940,0,1,142,235), *turn(10620,12,23,4)]),
    (11160, [(10950,0,2,142,350), (10954,0,3,239,323), (10985,0,3,142,235), (11150,0,1,142,235)]),
    (11310, [(11200,0,2,142,350), (11204,0,3,120,237), (11300,0,1,120,237), *turn(11160,-152,-7,15)]),
    (11480, [(11310,0,2,142,350), (11314,0,3,142,235), (11434,0,1,142,235), *turn(11440,159,0,16)]),
    (11650, [(11480,0,2,142,350), (11484,0,3,107,235), (11602,0,1,107,235), *turn(11608,146,3,15)]),
    (11860, [(11650,0,2,142,350), (11654,0,3,131,235), (11810,0,1,131,235), *turn(11815,-145,0,15)]),
    (11960, [(11882,1,2,642,345), (11958,1,1,642,345), *turn(11860,-81,-4,8)]),
    (12170, [(12092,1,2,642,345), (12160,1,1,642,345)]),
]

# Deliberately rush the keypad while exposed. Retry via the first Chinese menu item.
retry = lift + [
    (12300, [(12170,0,2,142,350), (12174,0,3,178,235), (12265,0,1,178,235), *turn(12267,-87,1,10)]),
    (12405, [(12314,1,2,642,345), (12336,0,2,142,350), (12340,0,3,172,239), (12371,1,1,642,345), (12399,0,1,172,239), *turn(12300,-46,-4,6)]),
    (12540, [(12405,0,2,142,350), (12409,0,3,121,235), (12528,0,1,121,235)]),
    (12650, [(12562,0,2,142,350), (12566,0,3,209,256), (12579,0,1,209,256), *turn(12540,54,32,7)]),
    (12850, [(12700,1,2,400,240), (12706,1,1,400,240), *turn(12650,-50,8,7)]),
    (13550, []),
    (14450, [(13560,0,2,628,202), (13566,0,1,628,202)]),
    (14600, [(14460,0,2,142,350), (14464,0,3,142,235), (14487,1,2,642,345), (14509,1,1,642,345), (14567,0,1,142,235)]),
]


# Clear the lift, tap the original action button and take the stairs through A3.
second = lift + [
    (12560, [(12172,1,2,673,30), (12178,1,1,673,30), (12325,0,2,142,350), (12329,0,3,178,235), (12390,0,1,178,235), (12415,1,2,642,345), (12455,1,1,642,345), (12485,1,2,642,345), (12548,1,1,642,345), *turn(12391,-100,0,10), *turn(12462,-21,-47,6)]),
    (12750, []),
    (12840, [(12750,1,2,642,345), (12821,1,1,642,345)]),
    (13035, [(12840,1,2,673,30), (12840,0,2,142,350), (12844,0,3,237,303), (12846,1,1,673,30), (12896,0,3,144,235), (13026,0,1,144,235), *turn(12935,13,44,8)]),
    (13100, [*turn(13035,-273,0,25)]),
    (13155, [(13110,1,2,642,345), (13150,1,1,642,345), *turn(13100,-31,18,4)]),
    (13480, [(13380,0,2,142,350), (13384,0,3,142,235), (13450,0,1,142,235), *turn(13155,95,0,10)]),
    (13700, [(13530,0,2,142,350), (13534,0,3,142,235), (13590,0,1,142,235), *turn(13480,198,-2,20)]),
    (14150, [(13705,1,2,599,394), (13711,1,1,599,394)]),
    (14550, [*turn(14150,-288,0,27)]),
    (14790, [(14550,0,2,142,350), (14554,0,3,98,235), (14730,0,1,98,235), *turn(14737,155,0,16)]),
    (14850, [*turn(14790,-162,-6,16)]),
    (15080, [(14890,0,2,142,350), (14894,0,3,127,235), (15070,0,1,127,235), *turn(14850,159,-2,15)]),
    (15230, [(15080,0,2,142,350), (15084,0,3,142,235), (15188,0,1,142,235), *turn(15190,-152,6,15)]),
    (15510, [(15230,0,2,142,350), (15234,0,3,126,456), (15460,0,1,126,456), *turn(15465,145,0,15)]),
    (15840, [(15510,0,2,142,350), (15514,0,3,133,235), (15830,0,1,133,235)]),
    (16170, [(15882,0,2,142,350), (15886,0,3,142,241), (16160,0,1,142,241), *turn(15840,-149,-6,16)]),
    (16380, [(16212,0,2,142,350), (16216,0,3,117,236), (16320,0,1,117,236), *turn(16170,-154,3,15)]),
]


def check(log, route=segments):
    lines=log.splitlines()
    if not lines or not lines[-1].startswith(f'PASS GLES2 frames={route[-1][0]} '):
        raise ValueError('short replay')
    if 'LOAD app/CheckPoint.bin bytes=246 crc=a82cc119' not in lines:
        raise ValueError('wrong checkpoint')
    writes=int(route is second)
    if not re.search(rf'^SESSION save=6 .*writes={writes} recovered=false .*missing=0 errors=0$',log,re.M):
        raise ValueError('save or audio error')
    contacts=check_contacts(log,route)
    if route is retry:
        return check_retry(lines,contacts)
    if route is second:
        expected='SAVE app/CheckPoint.bin bytes=246 crc=6aafc1a8'
        saves=[line for line in lines if line.startswith('SAVE ')]
        if saves!=[expected] or 'cin_MCdeath.ogg' in log:
            raise ValueError('wrong second floor save or death')
        before=log[:log.index(expected)]
        keys=re.findall(r'^STAMP .* cin_computer_typing\.ogg$',before,re.M)
        if len(keys)!=8 or 'CIN_L02_C02_02_LEWIS.ogg' not in before.split(keys[-1])[-1]:
            raise ValueError('missing keypad or Lewis confirmation')
        print(f'PASS lift activated and second floor checkpoint, {contacts} contacts')
        return
    shots=re.findall(r'^STAMP (\d+) \d+ playSound \d+ lvl_M16_shoot\.ogg$',log,re.M)
    pickup=re.findall(r'^STAMP (\d+) \d+ playSound \d+ sfx_ammo_pickup\.ogg$',log,re.M)
    if len(shots)!=9 or not 87000<int(shots[0])<88200 or not 101000<int(shots[-1])<103000:
        raise ValueError('unexpected firing sequence')
    if len(pickup)!=1 or not 105000<int(pickup[0])<108000:
        raise ValueError('did not reach the ammo pickup')
    print(f'PASS A1 stairs, {contacts} contacts, {len(shots)} shots, ammo at {pickup[0]} ms')


def check_retry(lines, contacts):
    pos=0
    checkpoint='LOAD app/CheckPoint.bin bytes=246 crc=a82cc119'
    for event in ('CIN_L02_C02_01_LEWIS.ogg','CIN_L02_C02_01A_LEWIS.ogg',
                  'cin_MCdeath.ogg','mus_lose.ogg','sfx_menu_click.ogg',
                  checkpoint,'mus_oilrig_idle.ogg'):
        for i in range(pos,len(lines)):
            line=lines[i]
            if line==event or (line.startswith('STAMP ') and line.endswith(' '+event)):
                pos=i+1
                break
        else:
            raise ValueError(f'missing or out of order: {event}')
    if any(line.startswith('SAVE ') or (line.startswith('LOAD app/CheckPoint.bin') and line!=checkpoint)
           for line in lines):
        raise ValueError('unexpected save or different checkpoint')
    sounds=[line.split()[-1] for line in lines[pos:] if line.startswith('STAMP ') and ' playSound ' in line]
    shots=sounds.count('lvl_M16_shoot.ogg')
    steps=sum(s.startswith('lvl_foot_step_') for s in sounds)
    if shots!=5 or steps<2:
        raise ValueError(f'retry movement/fire failed: {steps} steps and {shots} shots')
    print(f'PASS lift approach and retry, {contacts} contacts, {steps} footsteps, {shots} shots after retry')


def check_reload(log):
    loads=[line for line in log.splitlines() if line.startswith('LOAD app/CheckPoint.bin')]
    if not loads or set(loads)!={'LOAD app/CheckPoint.bin bytes=246 crc=6aafc1a8'}:
        raise ValueError('not the new checkpoint')
    if (not log.splitlines()[-1].startswith('PASS GLES2 frames=3100 ')
            or not re.search(r'^SESSION save=7 .*writes=0 recovered=false .*missing=0 errors=0$',log,re.M)
            or 'mus_oilrig_action_low.ogg' not in log or 'cin_MCdeath.ogg' in log
            or len(re.findall(r'^STAMP .* sfx_alarm_loop\.ogg$',log,re.M))<2):
        raise ValueError('cold reload or audio failed')
    print('PASS second floor cold reload and alarm')


if __name__=='__main__':
    args=sys.argv[1:]
    route=segments
    if args[:1]==['--retry']:
        route=retry
        args=args[1:]
    elif args[:1]==['--second']:
        route=second
        args=args[1:]
    if args==['--events']:
        print(encode(route))
    elif len(args)==2 and args[0]=='--reload':
        check_reload(Path(args[1]).read_text(encoding='utf8',errors='replace'))
    elif len(args)==1:
        check(Path(args[0]).read_text(encoding='utf8',errors='replace'),route)
    else:
        raise SystemExit('oil-stairs.py [--retry | --second] (--events | LOG) or --reload LOG')
