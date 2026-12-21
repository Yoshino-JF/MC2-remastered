"""Profile-guided A32 translation in a disposable Windows desktop runner."""
from dataclasses import dataclass
import re


def check(ok, message):
    if not ok:
        raise RuntimeError(message)


@dataclass(frozen=True)
class Trial:
    name: str
    mib: int
    warm: bool = False
    alternate: bool = False

    def configure(self, env, folder):
        env['RD_JIT_MIB'] = str(self.mib)
        if self.alternate:
            env['RD_JIT_ALTERNATE'] = '1'
        plan = folder / 'cold.keys'
        if self.name == 'cold64':
            check(not plan.exists(), 'Expected a new training directory')
            env['RD_JIT_RECORD'] = str(plan)
        if self.warm:
            check(plan.is_file(), 'Missing cold trace from this run')
            env['RD_JIT_WARM'] = str(plan)


@dataclass(frozen=True)
class WarmTrial:
    name: str
    warm: bool
    alternate: bool

    def configure(self, env, folder):
        if self.warm:
            env['RD_WARM_TEST'] = '1'
        if self.alternate:
            env['RD_JIT_ALTERNATE'] = '1'


def warm_study(args, replay):
    """Same plan and slice implementation as the phone, with synthetic idle time."""
    check(args.profile and not (args.jit_study or args.benchmark or args.trace_cpu or args.control_repeats),
          'A separate warm study with a desktop checkpoint is required')
    work = args.work.resolve()
    routes = []
    for alternate in (False, True):
        for warm in (False, True):
            name = ('turn-' if alternate else '') + ('warm' if warm else 'cold')
            trial = WarmTrial(name, warm, alternate)
            evidence, bench, guards = replay(work, args.profile, 'oil', 90, bench='gpu', jit=trial,
                                              warp=args.warp, split_above=args.split_above)
            path = work / f'oil-90-gpu-{name}.log'
            rows = [s for s in path.read_text(errors='replace').splitlines() if s.startswith('WARM_SESSION ')]
            check(len(rows) == int(warm), f'Unexpected warm completion count in {path}')
            if warm:
                fields = {k:int(v) for k,v in re.findall(r'(\w+)=(\d+)', rows[0])}
                check(fields['built'] > 0 and fields['built']+fields['hits'] == 3435
                      and fields['slices'] <= fields['end'] < 3801, rows[0])
                check((evidence, guards) == control, f'Prewarming changed {name} replay')
            else:
                control = evidence, guards
                routes.append(evidence)
            print(name, 'p99Us', bench['p99Us'], *rows, flush=True)
    check(routes[0] != routes[1], 'Turn did not change input')
    print('PASS pinned warm plan, both inputs, motion guards, events, saves and final pixels')


def stats(path, first, last):
    lines = path.read_text(encoding='utf-8', errors='replace').splitlines()
    def rows(prefix):
        return [{k:int(v) for k,v in re.findall(r'(\w+)=(\d+)', line)}
                for line in lines if line.startswith(prefix + ' ')]
    full = rows('JIT')
    check(len(full) == last and all(r['tick'] == i+1 for i,r in enumerate(full)), path)
    check(all(r['hits']+r['fresh']+r['again'] == r['lookups'] for r in full), path)
    check(all(r['firstNs']+r['againNs']+r['clearNs'] <= r['runNs'] for r in full), path)
    def totals(data):
        return {key:sum(row[key] for row in data) for key in data[0]}
    window = totals(full[first-1:last])
    entire = totals(full)
    warm, = rows('WARM')
    bench, = rows('BENCH')
    return entire, window, warm, bench


def study(args, replay):
    check(args.profile and not (args.control_repeats or args.benchmark or args.trace_cpu),
          'A separate JIT study with a desktop checkpoint is required')
    work = args.work.resolve()
    opts = dict(warp=args.warp, split_above=args.split_above)
    refs = {}
    results = {}
    for trial in (Trial('cold16',16), Trial('cold64',64), Trial('warm64',64,True),
                  Trial('cold128',128), Trial('warm128',128,True),
                  Trial('turn64',64,False,True), Trial('turnwarm64',64,True,True)):
        if trial.alternate not in refs:
            control = Trial('ref-turn' if trial.alternate else 'ref',16,False,trial.alternate)
            refs[trial.alternate] = replay(work, args.profile, 'oil', 0, jit=control, **opts)
        evidence, _, guards = replay(work, args.profile, 'oil', 90, bench='gpu', jit=trial, **opts)
        check(evidence == refs[trial.alternate], f'{trial.name} diverged from 60 Hz control')
        path = work / f'oil-90-gpu-{trial.name}.log'
        total, w, warm, bench = stats(path, 3801, 4160)
        cost = w['firstNs']+w['againNs']+w['clearNs']
        print('JIT_SUM', trial.name, 'clears', total['clears'], 'compiled', total['fresh'],
              'recompiled', total['again'], 'hits', w['hits'], 'lookups', w['lookups'],
              'windowFresh', w['fresh'], 'windowAgain', w['again'],
              'compileMs', round(cost/1e6,2), 'otherRunMs', round((w['runNs']-cost)/1e6,2),
              'prewarmUs', warm['totalUs'], 'peakUs', warm['peakUs'], 'p99Us', bench['p99Us'],
              'windowUs', bench['wallUs'], flush=True)
        results[trial.name] = (total,w,warm,guards)
        if trial.warm:
            control = results[f'turn{trial.mib}' if trial.alternate else f'cold{trial.mib}']
            check(guards == control[3], 'Motion guard counts diverged')
            check(warm['visited'] == warm['planned'] == results['cold64'][1]['fresh'] > 0
                  and 0 < warm['last'] < 3801 and not total['clears'], 'Incomplete prewarm')
            check(w['fresh']+w['again'] < control[1]['fresh']+control[1]['again'],
                  'No reduction in timed compilation')
    check(refs[False] != refs[True], 'Alternate input did not change the guest trace')
    print('PASS JIT measurement, trained and unseen-input replays, guest events, saves and final pixels')
