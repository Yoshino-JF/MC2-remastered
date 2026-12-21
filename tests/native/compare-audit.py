"""Compare a full Direct60 control and an isolated compare-import probe."""
import argparse
import hashlib
from pathlib import Path
import re


def check(ok, msg):
    if not ok:
        raise RuntimeError(msg)


def files(folder, name):
    slots = sorted((folder / (name + '-profile')).glob('slot[0-3]'))
    check(slots, f'{name} missing save slots')
    return {p.name: hashlib.sha256(p.read_bytes()).digest()
            for p in slots + [folder / (name + '.bin')]}


def audit(control, trial):
    for scene in ('drop', 'oil'):
        for mode in ('direct', 'resume'):
            name = f'{scene}-baseline-{mode}'
            def events(root):
                data = (root / (name + '.log')).read_text(encoding='utf8').splitlines()
                check(sum(s.startswith('PASS GLES2 ') for s in data) == 1, name)
                return [s for s in data if s.startswith(
                    ('PASS GLES2 ', 'STAMP ', 'INPUT ', 'AUDIO ', 'oilMs ', 'SESSION ', 'SAVE ',
                     'LOAD ', 'DROP t=', 'DROP OK ', 'RESUME_TEST'))]
            check(events(control) == events(trial), f'{name} events or guest counters changed')
            check(files(control, name) == files(trial, name), f'{name} frame or slots differ')
            hits = re.findall(r'^COMPARE fast=(\d+)$', (trial / (name + '.log')).read_text(), re.M)
            check(len(hits) == 1 and int(hits[0]) > 0, f'{name} missing fast path')
            print(f'PASS {name} fast={hits[0]} guest counters, events, saves, final frame equal')


if __name__ == '__main__':
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('control', type=Path)
    p.add_argument('trial', type=Path)
    args = p.parse_args()
    audit(args.control, args.trial)
