"""Read only our PC test log. Do not consider a one-sample rate to be a resume result."""
from pathlib import Path
import re
import sys


def require(ok, why):
    if not ok:
        raise ValueError(why)


def review(lines):
    phases = [line for line in lines if line.startswith(('PASS ', 'SAMPLE ', 'TOUCH ', 'RESUME '))]
    require(len(phases) == 10 and phases[0] == 'PASS installed private build', 'incomplete test')
    require(phases[1] == phases[7] == 'PASS cleanup confirmed', 'no trial cleanup')
    require(phases[-2] == 'PASS restored 0.8.0 29c1d464189abf791a7386e4b32b5d53d7b68bf7ddcd99fc6fc9716244fcd2ca'
            and phases[-1] == 'PASS removed empty reservation', 'device not restored')
    samples = phases[2:7]
    require([s.split()[0] for s in samples] == ['SAMPLE','TOUCH','SAMPLE','TOUCH','RESUME'], 'order')
    require(len({s.split()[3] for s in samples})==1,'process restart')
    data = []
    for i,s in enumerate(samples):
        values = dict(re.findall(r'\b(\w+)=(\S+)',s))
        require('GLES2 window 2436x1120 input=800x480' in s and 'cap=60 mode=direct' in s, 'mode')
        require(values['enabled'] == str(int(i>=2)) and values['pauses'] == str(int(i==4)), 'layout or pause')
        require(values['audio']=='1' and values['missing']==values['errors']=='0', 'mixer')
        require(values['recovered']=='false' and values['save']==str(int(i>=2)), 'isolated slot')
        if i in (1,3,4):
            require(values['touches']=='2' and values['lastDown'].startswith('0/400,240@'), 'center input')
        require(' · n=180 ' in s and 'rates end=' in s, 'incomplete timing')
        data.append(values)
    require(int(data[0]['writes'])>0 and int(data[2]['reads'])>0, 'no save/load')
    require(int(data[4]['frames'])>int(data[3]['frames']) and int(data[4]['pausedMs'])>0, 'no resumed frames')
    return data


if __name__=='__main__':
    rows = Path(sys.argv[1]).read_text(encoding='utf-8-sig').splitlines()
    result = review(rows)
    for before,after in [('enabled=1','enabled=0'),('PASS cleanup confirmed','missing'),
                         (' · n=180 ',' · n=1 '),('pauses=1 ','pauses=0 '),('400,240@','500,240@'),
                         ('errors=0','errors=1'),('PASS restored','FAIL restored')]:
        try:
            review('\n'.join(rows).replace(before,after,1).splitlines())
        except ValueError:
            continue
        raise RuntimeError('accepted '+before)
    print('PASS both layouts, input, save/load, resume, cleanup, rollback and seven invalid cases')
    print('swapFPS start/default, start/enlarged, resume:', *(result[i]['swapFPS'] for i in (0,2,4)))
