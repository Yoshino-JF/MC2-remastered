"""Verify a real shifted HUD replay against its unchanged desktop control."""
import argparse
from pathlib import Path
import re
import runpy

study = runpy.run_path(str(Path(__file__).with_name('hud-study.py')))
require = study['require']


def final_pixels(control, trial, width, height, logical):
    # Compare full pixels including alpha. Check both the newly covered area
    # and that no visible change leaks to the rest of the screen.
    a, b = [memoryview(p.read_bytes()).cast('I') for p in (control, trial)]
    require(len(a) == len(b) == width*height, 'wrong framebuffer size')
    w,h = map(int,logical.split('x'))
    # Rectangle encloses the original/moved group including the two background
    # quads. Use loose bounds from the three measured HUD layouts, plus raster slack.
    old_x, old_y = {'853x480':(738,343),'1024x471':(895,336),'1024x461':(895,328)}[logical]
    x0 = int(((w-1)*(1-20/799)-(w-1-old_x)*1.125)*width/w)-3
    y0 = int(((h-1)*(1-16/479)-(h-1-old_y)*1.125)*height/h)-3
    old_x, old_y = int(old_x*width/w)-2, int(old_y*height/h)-2
    count = new_x = new_y = 0
    for y in range(height):
        start = y*width
        stop = start+(width if y<y0 else x0)
        require(a[start:stop] == b[start:stop], f'pixel changed outside HUD at row {y}')
        for off in range(stop,start+width):
            if a[off] != b[off]:
                count += 1
                new_x += (off-start < old_x)
                new_y += (y < old_y)
    require(min(new_x,new_y)>100, f'missing shifted pixels: {new_x}/{new_y}')
    return count


def compare(control, trial, size, group, expected_pause=True):
    width,height = map(int,size.split('x'))
    logical = f'{min(1024,(width*480+height//2)//height)}x{min(480,(height*1024+width//2)//width)}'
    base = control/f'hud-{group}'
    moved = trial/f'hud-{group}-layout'
    a,b = [p.with_suffix('.log').read_text(errors='replace') for p in (base,moved)]
    expected = study['EXPECTED'][logical][list(study['GROUPS']).index(group)]
    study['check_taps'](a, group, logical, expected)
    study['check_taps'](b, group, logical, expected)
    require(b.splitlines().count('RESUME_TEST') == (7 if group=='edge' and expected_pause else 0),
            'resume count mismatch')
    for prefix in ('INPUT ', 'STAMP ', 'LOAD ', 'SAVE ', 'HUD_BOX '):
        def records(text):
            return [line for line in text.splitlines() if line.startswith(prefix)]
        require(records(a) == records(b), f'guest divergence: {prefix}')
    def counters(text):
        return re.findall(r'^PASS GLES2 (.+) color_bins=', text, re.M)
    require(len(counters(a))==1 and counters(a)==counters(b), 'guest or draw count changed')
    for slot in range(4):
        saves = [p.with_name(p.name+'-profile')/f'slot{slot}' for p in (base,moved)]
        require(saves[0].read_bytes()==saves[1].read_bytes(), f'slot {slot} changed')
    packets = [(int(t),int(x,16),int(y,16)) for t,x,y in
               re.findall(r'^HUD_INPUT (\d+) ([0-9a-f]+) ([0-9a-f]+)$',b,re.M)]
    start, period = study['START'],study['PERIOD']
    require(len(packets)==20 and all(raw==sent for t,raw,sent in packets if t<start),
            'menu or intro input changed')
    frames = [int(t) for t in re.findall(r'^HUD_LAYOUT (\d+) parts=4$',b,re.M)]
    for i,(x,y) in enumerate(study['GROUPS'][group]):
        tick = start+i*period
        require(frames.count(tick+6)==1, f'group missing at {tick+6}')
        for offset,edge in ((0,2),(8,1)):
            packet = (edge<<20)|(x<<10)|y
            require(any(t==tick+offset and raw!=guest and guest==packet for t,raw,guest in packets),
                    f'no remapped gesture {tick+offset}')
    diff = final_pixels(base.with_suffix('.bin'),moved.with_suffix('.bin'),width,height,logical)
    print(f'PASS {size} {group} layout: identical guest/audio/saves, {diff} changed pixels confined to HUD')


if __name__=='__main__':
    parser=argparse.ArgumentParser()
    parser.add_argument('folder',type=Path)
    parser.add_argument('size')
    parser.add_argument('--trials',type=Path,help='audit previously completed layout runs in a separate folder')
    args=parser.parse_args()
    for group in study['GROUPS']:
        if not args.trials:
            study['run'](args.folder.resolve(),args.size,group,True)
        compare(args.folder,args.trials or args.folder,args.size,group)
