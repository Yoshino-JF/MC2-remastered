"""Check glyph coverage, events and artifacts against a Direct60 control and stock run."""
import argparse
import hashlib
import re
from pathlib import Path


def check(ok, reason):
    if not ok:
        raise RuntimeError(reason)


def digest(path):
    return hashlib.sha256(path.read_bytes()).digest()


class Run:
    def __init__(self, directory, name, trial=False):
        path = directory / (name + '.log')
        raw = path.read_text(encoding='utf-8', errors='strict').splitlines()
        check(raw.count('GLYPH_TRIAL') == int(trial), f'{path}: unexpected training count')
        self.prime = raw[:raw.index('GLYPH_TRIAL')] if trial else []
        check(not any(s.startswith(('FAIL', 'GLYPH_RANGE', 'GLYPH_FAIL')) for s in raw), path)
        self.lines = raw[raw.index('GLYPH_TRIAL') + 1:] if trial else raw
        self.events = [s for s in self.lines if s.startswith(
            ('STAMP ', 'INPUT ', 'AUDIO ', 'oilMs ', 'SESSION ', 'SAVE ', 'DROP t=', 'DROP OK ', 'RESUME_TEST'))]
        result = self.filter('PASS GLES2 ')
        check(len(result) == 1 and self.events, f'{path}: incomplete run')
        self.ticks = int(re.search(r'\bticks=(\d+)', result[0])[1])
        self.summary = re.sub(r'\bticks=\d+', 'ticks=*', result[0])
        self.image = digest(path.with_suffix('.bin'))
        self.slots = {p.name: digest(p) for p in (directory / (name + '-profile')).glob('slot[0-3]')}
        check(self.slots, f'{path}: missing saves')
        self.coverage = self.filter('GLYPH_OUT ')

    def filter(self, prefix):
        return [s for s in self.lines if s.startswith(prefix)]

    def compare(self, other, name):
        for field in ('events', 'summary', 'image', 'slots'):
            check(getattr(self, field) == getattr(other, field), f'{name}: {field} mismatch')


def burst(run):
    rows = [s.split() for s in run.filter('GLYPH_OUT 1508 ')]
    unique = {(s[2], s[3]): tuple(s[4:]) for s in rows}
    check(len(rows) == len(unique) and rows, 'burst missing or repeated glyph keys')
    return unique


def audit(stock, control, cross, strict=False):
    scenes = {}
    for scene in ('drop', 'oil'):
        for mode in ('direct', 'resume'):
            name = f'{scene}-baseline-{mode}'
            original = Run(stock, name)
            cold = Run(control, name)
            warm = Run(cross, name, True)
            original.compare(cold, name)
            original.compare(warm, name)
            check(original.ticks == cold.ticks, f'{name}: observer changed guest ticks')
            check(cold.coverage and cold.coverage == warm.coverage, f'{name}: bitmap consumer differed')
            for run in (cold, warm):
                check(len(run.coverage) == len(run.filter('GLYPH ')) + len(run.filter('GLYPH_HIT ')),
                      f'{name}: incomplete bitmap trace')
            keys = burst(cold)
            scenes[scene] = keys
            hits = [s.split() for s in warm.filter('GLYPH_HIT 1508 ')]
            if strict:
                def identities(lines):
                    return {tuple(re.findall(r'\b(?:face|stream|desc|map)=(\w+)', line))
                            for line in lines if line.startswith('GLYPH_FACE ') and ' px=10 ' in line}
                seeded, actual = identities(warm.prime), identities(warm.lines)
                check(seeded and actual and all(len(row) == 4 for row in seeded | actual),
                      f'{name}: no instance evidence')
                check((seeded == actual) if scene == 'drop' else not seeded.intersection(actual),
                      f'{name}: unexpected font identity')
            if strict and scene == 'oil':
                check(warm.filter('GLYPH_GATE accepted=1 '), f'{name}: font never qualified')
                check(not warm.filter('GLYPH_HIT '), f'{name}: reused another instance')
                check(original.ticks == warm.ticks,
                      f'{name}: miss drift {original.ticks-warm.ticks} ticks for {len(warm.coverage)} glyphs')
                print(f'PASS {name} instance change, {len(warm.coverage)} outputs equal, no hits or tick drift')
                continue
            check(hits and all((s[2], s[3]) in scenes['drop'] and (s[2], s[3]) in keys
                               for s in hits), f'{name}: unverified training source')
            delta = original.ticks - warm.ticks
            check(delta > 0, f'{name}: no work saved')
            print(f'PASS {name} glyphs={len(cold.coverage)} burst={len(keys)} hits={len(hits)} '
                  f'savedSessionTicks={delta} outputs=equal')
    common = scenes['drop'].keys() & scenes['oil'].keys()
    check(common and all(scenes['drop'][k] == scenes['oil'][k] for k in common),
          'cross-level bitmap mismatch')
    print(f'PASS matching bitmap keys across levels={len(common)}')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--strict', action='store_true', help='expect a full fallback on the second font instance')
    for arg in ('stock', 'control', 'cross'):
        parser.add_argument(arg, type=Path)
    args = parser.parse_args()
    audit(args.stock, args.control, args.cross, args.strict)
