"""Run after compiling with transition.ps1 -FixedRate. No device, guest writes
or native runtime modifications outside the isolated desktop test profiles."""
from concurrent.futures import ThreadPoolExecutor
from functools import partial
from pathlib import Path
import argparse
import hashlib
import os
import re
import shutil
import subprocess

ROOT = Path(__file__).resolve().parents[2]
WINDOWS = {
    'drop': (3301, 3480), 'fault': (3301, 3480),
    'intro': (2951, 3440), 'intro-tail': (3407, 3407), 'intro-3412': (3412, 3412),
    'oil': (3801, 4160), 'sweep': (4141, 4440),
}


def baseline(scene):
    return 'drop' if scene in ('drop', 'fault') else 'oil'


def require(ok, msg):
    if not ok:
        raise RuntimeError(msg)


def replay(folder, source, scene, hz, repeats=0, warp=False, trace_draw=-1, split_above=0,
           bench='', jit=None, flush_above=0, live='', uhd=False, direct=None, pause=False):
    oil = baseline(scene) == 'oil'
    first, last = WINDOWS[scene]
    limit = 4460 if oil else 3505
    name = f'{scene}-{hz or "baseline"}'
    if live:
        name += '-' + live
    if direct:
        name += '-resume' if pause else '-direct'
    if bench:
        name += '-' + bench
    if jit:
        name += '-' + jit.name
    profile = folder / (name + '-profile')
    profile.mkdir()
    if oil:
        for slot in source.glob('slot[0-3]'):
            shutil.copyfile(slot, profile / slot.name)
    env = {k: v for k, v in os.environ.items() if not k.startswith('RD_')}
    if direct and (folder / 'glyph-reuse.flag').is_file():
        training = folder / (name + '-training')
        training.mkdir()  # empty profile always selects the first mission
        env['RD_GLYPH_PRIME'] = str(training)
    walking = live in ('walk-control', 'parallel-walk')
    if walking:
        env['RD_WALK_TEST'] = '1'
    if live in ('control', 'walk-control'):
        env['RD_LIVE_CONTROL'] = '1'
    if live == 'reference':
        env['RD_LIVE_REFERENCE'] = '1'
    if live.startswith('parallel'):
        env['RD_PARALLEL'] = '1'
    if live == 'parallel-failure':
        env['RD_PIPE_FAIL'] = '1'
    if live == 'parallel-reordered':
        env['RD_REORDER'] = '1'
    if live == 'parallel-shake':
        env.update(RD_PHONE_SLOTS='1', RD_SHAKE_CUT='1', RD_PROBE_WEAPON='1')
    if warp and live in ('reference', 'live', 'parallel', 'parallel-reordered'):
        env['RD_AUDIT_VIEWS'] = '1'
    if live in ('live', 'parallel', 'parallel-reordered') and oil:
        env['RD_PROBE_WEAPON'] = '1'
    if live in ('switch', 'parallel-switch'):
        env.update(RD_LIVE_SWITCH='1', RD_PAUSE_TEST='1')
    if bench:
        env['RD_BENCH'] = bench
    if jit:
        jit.configure(env, folder)
    if warp:
        env['RD_WARP'] = '1'
    if split_above:
        env.update(RD_SPLIT_TRIANGLES='1', RD_SPLIT_ABOVE=str(split_above))
    if flush_above:
        env['RD_FLUSH_ABOVE'] = str(flush_above)
    if trace_draw >= 0:
        env.update(RD_TRACE_STAGE='1', RD_STAGE_DRAW=str(trace_draw))
    env.update(RD_TEST_PROFILE=str(profile), RD_RATE_TEST='60', RD_TRACE_AUDIO='1',
               RD_TEST_SIZE='800x480')
    if uhd:
        env.update(RD_TEST_SIZE='3840x2160', RD_PHONE_SLOTS='1')
    if direct:
        env['RD_TEST_SIZE'] = direct
        if not pause and (folder / 'hud-study.flag').is_file():
            # Observe only one side of the existing pixel/audio/save comparison.
            env['RD_DRAW_FRAMES'] = ('3950,3970,4185,4395' if oil else '390,3384')
        if pause:
            env['RD_PAUSE_TEST'] = '1'
    if not oil:
        # Position only at the start of the approach. Force fixed time at all
        # times; do not use the region hint to change logic or render rate.
        env.update(RD_DROP_MODE='60', RD_DROP_DX='165')
    else:
        env['RD_LAB_SWEEP'] = '1'
    if scene == 'fault':
        env.update(RD_TEST_CUT='3340', RD_TEST_SKIP='3360', RD_TEST_DIFF='3380')
    if scene == 'drop':
        env['RD_PIXEL_PROBE'] = '3384'
    if scene == 'intro':
        env['RD_PIXEL_PROBE'] = '3028'
    if scene in ('intro-tail', 'intro-3412'):
        env['RD_PIXEL_PROBE'] = str(first)
    if repeats:
        first = last = int(env['RD_PIXEL_PROBE'])
        env['RD_PROBE_REPEATS'] = str(repeats)
    if hz:
        env.update(RD_PRESENT_HZ=str(hz), RD_FIXED_BEGIN=str(first), RD_FIXED_END=str(last))
    log = folder / (name + '.log')
    frame = folder / (name + '.bin')
    with log.open('wb') as out:
        run = subprocess.run([folder/'run.exe', 'out/rd-lab/game.so', 'out/rd-preview/sample.bin',
                              str(limit), frame, '155', '4' if oil else '2'],
                             env=env, cwd=ROOT, stdout=out, stderr=subprocess.STDOUT,
                             timeout=60 if live == 'parallel-failure' else None)
    lines = log.read_text(encoding='utf-8', errors='replace').splitlines()
    if 'RD_GLYPH_PRIME' in env:
        require(run.returncode == 0 and lines.count('GLYPH_TRIAL') == 1,
                f'{name} training failed ({run.returncode}): {lines[-4:]}')
        lines = lines[lines.index('GLYPH_TRIAL') + 1:]
        hits = any(line.startswith('GLYPH_HIT ') for line in lines)
        require(any(line.startswith('GLYPH_GATE accepted=1 ') for line in lines),
                f'{name} verified font not seen')
        require(hits != oil, f'{name} expected same-instance hits only on prison replay')
    if live == 'parallel-failure':
        require(run.returncode == 1 and any(l.startswith('FAIL injected presentation error') for l in lines),
                f'{log} unexpected worker exit {run.returncode} {lines[-3:]}')
        print('PASS render thread failure propagated and joined', flush=True)
        return
    backend = next((l for l in lines if l.startswith('BACKEND ')), '')
    require(backend and (not warp or 'Microsoft Basic Render Driver' in backend),
            f'{log} unexpected renderer {backend} rc={run.returncode} {lines[-3:]}')
    if scene == 'drop' and hz in (0, 60):
        print(backend, flush=True)
    if trace_draw >= 0:
        for line in lines:
            if line.startswith(('STAGE ', 'BEFORE ')):
                print(name, line, flush=True)
    if repeats:
        counts = [int(m[1]) for l in lines if (m := re.fullmatch(
            rf'REPEAT tick={first} hash=[0-9a-f]+ n=(\d+)', l))]
        print(name, 'control counts', sorted(counts, reverse=True), log, flush=True)
        require(sum(counts) == repeats, f'{log} incomplete control probe rc={run.returncode} {lines[-5:]}')
    require(not run.returncode and any(l.startswith(f'PASS GLES2 frames={limit} ') for l in lines),
            f'{log} rc={run.returncode} {lines[-5:]}')
    if oil:
        require(any('M16cues=30 spanMs=2417' in l and 'line6=35084' in l for l in lines), log)
        touches = 59 if walking else (66 if jit and jit.alternate else 56)
        require(any(l.startswith('PASS GLES2 ') and f' touches={touches} ' in l for l in lines), log)
    else:
        require('DROP OK 60 landed=true bounced=false protected=0 released=false' in lines, log)
    if direct:
        require(lines.count('RESUME_TEST') == ((7 if oil else 6) if pause else 0), f'{name} resume count')
        width, height = map(int, direct.split('x'))
        require(frame.stat().st_size == width*height*4, f'{name} framebuffer size {direct}')
        if oil:
            aim = next((i for i, l in enumerate(lines) if l.startswith('INPUT 73000 ')), None)
            require(aim is not None, f'{name} missing final aim tap')
            require(not any(l.startswith('AUDIO playSound ') and 'lvl_M16_shoot.ogg' in l
                            for l in lines[aim:]), f'{name} aim tap fired weapon at {direct}')
        require(not any(l.startswith(('LIVE ', 'TRIM ', 'POSE ', 'FIXED ', 'pipe ')) for l in lines), name)
        ns = sorted(int(l.split()[2]) for l in lines if l.startswith('DIRECT '))
        n = len(ns)
        require(n == (300 if oil else 180) and min(ns) > 0, f'{name} samples={n}')
        print(f'{name} host only, unpaced, n={n} p50={ns[n//2]/1e6:.2f}ms p95={ns[n*95//100-1]/1e6:.2f}ms', flush=True)
    if live and live not in ('control', 'walk-control'):
        line = next((l for l in lines if l.startswith('LIVE ')), '')
        vals = {k: int(v) for k, v in re.findall(r'(\w+)=(\d+)', line)}
        trim = next((l for l in lines if l.startswith('TRIM ')), '')
        saved = {k: int(v) for k, v in re.findall(r'(\w+)=(\d+)', trim)}
        if live == 'reference':
            require(saved.get('base') == saved.get('end') == 0, f'{name} {trim}')
        else:
            require(saved.get('base', 0) > 0 and saved.get('end', 0) > 0,
                    f'{name} missing draw reductions {trim}')
        print(name, trim, flush=True)
        require(vals.get('ticks') == limit and limit < vals['views'] <= limit*3//2
                and 0 < vals['mixed'] <= limit, f'{name} {line}')
        if walking:
            walk = next((l for l in lines if l.startswith('WALK ')), '')
            print(name, walk, flush=True)
            w = {k: int(v) for k, v in re.findall(r'(\w+)=(\d+)', walk)}
            # Tick 3996 is a partial capture at FBO creation. The remaining
            # offscreen draws must keep both first-person meshes together.
            require(w.get('held') == 120 and w['rescued'] >= 50 and w['mixed'] >= 115
                    and w['split'] == 0 and w['skipped'] == 1 and w['off'] == 59
                    and w['offMixed'] >= 57, f'{name} {walk}')
            off = next((l for l in lines if l.startswith('FORE ')), '')
            fg = {k: int(v) for k, v in re.findall(r'(\w+)=(\d+)', off)}
            require(fg.get('checks') == w['offMixed'] == fg['moved'] == fg['diffs']
                    and fg['unexpected'] == 0, f'{name} offscreen pixels {off}')
            print(name, off, flush=True)
        elif oil:
            # Of 300 ticks, 18 lack matching poses. Never submit those as
            # mixed. Switching adds 100 manual ticks and one reset endpoint.
            expected = (390, 181) if live.endswith('switch') else (441, 282)
            if live == 'parallel-shake':
                # Two additional unsafe offscreen poses now hold the entire view.
                expected = (426, 265) if uhd else (436, 275)
                shake = next((l for l in lines if l.startswith('SHAKE ')), '')
                require(shake == 'SHAKE forced=7 original=7 resumed=7 split=0', f'{name} {shake}')
                print(name, shake, flush=True)
            require((vals['sweep'], vals['sweepMixed']) == expected, f'{name} {line}')
        if live.startswith('parallel'):
            pipe = next((l for l in lines if l.startswith('pipe ')), '')
            p = {k: int(v) for k, v in re.findall(r'(\w+)=(\d+)', pipe)}
            require(p.get('sent') == limit and p['overlap'] > 0 and p['fences'] > 0, f'{name} {pipe}')
            print(name, pipe, flush=True)
            mesh = next((l for l in lines if l.startswith('mesh ')), '')
            stats = {k: int(v) for k, v in re.findall(r'(\w+)=(\d+)', mesh)}
            require(stats.get('errors') == 0 and stats['hits'] > stats['uploads'] > 0
                    and 0 < stats['mirrorKiB'] <= 32768 and stats['reusedKiB'] > 0, f'{name} {mesh}')
            print(name, mesh, flush=True)
            require(any(l.startswith('pipeUs end=') and ' n=120 logic=' in l for l in lines), f'{name} timings')
        if live.endswith('switch'):
            require(lines.count('RESUME_TEST') == 7, f'{name} missing resume')
        if live in ('parallel', 'parallel-reordered', 'parallel-shake'):
            pose = next((l for l in lines if l.startswith('POSE ')), '')
            counts = {k: int(v) for k, v in re.findall(r'(\w+)=(\d+)', pose)}
            require(counts.get('views', 0) >= (2000 if oil else 100) and counts['mapped'] > 0,
                    f'{name} foreground not recognized {pose}')
            if live in ('parallel-reordered', 'parallel-shake'):
                slots = '0/2/1' if live == 'parallel-shake' else '1/2/0'
                require(counts['reordered'] == counts['mapped'] and f'slots={slots}' in pose,
                        f'{name} reordered attributes not exercised {pose}')
            print(name, pose, flush=True)
        if live in ('live', 'parallel', 'parallel-reordered', 'parallel-shake') and oil:
            audit = next((l for l in lines if l.startswith('FORE ')), '')
            fg = {k: int(v) for k, v in re.findall(r'(\w+)=(\d+)', audit)}
            # FORE reads only the default target. Offscreen weapon draws in
            # the 4K replay are covered separately by the WALK check.
            expected_checks = 152 if uhd else vals['sweepMixed']
            require(fg.get('checks') == expected_checks == fg['moved'] and fg['unexpected'] == 0
                    and 0 < fg['diffs'] <= fg['moved'] and (not uhd or fg['diffs'] == 152),
                    f'{name} foreground mismatch {audit}')
            print(name, audit, flush=True)
        print(name, line, flush=True)
    if hz:
        if flush_above:
            submit = next((l for l in lines if l.startswith(f'SUBMIT above={flush_above} ')), '')
            require(submit, f'{name} missing submission diagnostic')
            print(name, submit, flush=True)
        prefix = 'STAGED ' if bench == 'gpu' else 'FIXED '
        summary = next((l for l in lines if l.startswith(prefix)), '')
        fields = {key: int(val) for key, val in re.findall(r'(\w+)=(\d+)', summary)}
        ticks = last - first + 1
        require(fields.get('hz') == hz and fields['ticks'] == ticks
                and fields['views'] == ticks * hz // 60
                and fields['lastNs'] == ticks * 1_000_000_000 // 60,
                f'{name} {summary}')
        if bench:
            report = next((l for l in lines if l.startswith(f'BENCH mode={bench} ')), '')
            stats = {k: int(v) for k, v in re.findall(r'(\w+)=(\d+)', report)}
            require(stats.get('ticks') == ticks and stats['views'] == fields['views']
                    and stats['wallUs'] > 0 and stats['raw'] > 0 and stats['bytes'] > 0
                    and stats['blends'] > ticks * 0.8 and stats['replays'] >= stats['blends']
                    and stats['staged'] == (fields['views'] if bench in ('gpu', 'audit') else 0)
                    and stats['checked'] == (fields['views'] if bench == 'audit' else 0)
                    and ((stats['reads'] == 0) == (bench == 'gpu')), f'{name} {report}')
            print(name, report, flush=True)
        if bench != 'gpu':
            require(sum(fields[k] for k in ('exact', 'skips', 'cuts', 'rejected', 'quarantine')) == ticks
                    and fields['originals'] == ticks - fields['exact'] + fields['held'],
                    f'{name} {summary}')
        if bench == 'gpu':
            require(fields['rejected'] == fields['quarantine'] == fields['exact'] == 0,
                    f'{name} {summary}')
        elif repeats:
            require(fields['exact'] == 1 and fields['moved'] == 0 and len(counts) == 1,
                    f'{name} {summary}')
        elif scene == 'fault':
            require(any(re.fullmatch(r'REJECT tick=3380 injected=1 candidatePixels=[1-9]\d*', l)
                        for l in lines) and any(l.startswith('CUT tick=3340 ') for l in lines)
                    and 'SKIP tick=3360 injected-resource-change' in lines
                    and fields['cuts'] == fields['skips'] == fields['rejected'] == 1
                    and fields['quarantine'] == last - 3380 and fields['originals'] == 156
                    and fields['duplicates'] == fields['held'] == 53, f'{name} {summary}')
        else:
            require(fields['rejected'] == fields['quarantine'] == 0
                    and fields['skips'] <= int(scene == 'oil')
                    and fields['exact'] >= ticks * 0.85 and fields['moved'] > fields['exact'] * 0.9
                    and fields['duplicates'] < fields['views'] // 20, f'{name} {summary}')
            if scene == 'drop':
                require(fields['duplicates'] == fields['cuts'] == 0, f'{name} {summary}')
            if scene == 'sweep':
                require('MOTION turns=32 fractional=32' in lines
                        and any(l.startswith('TURN tick=4203 ') for l in lines)
                        and fields['exact'] == ticks and fields['moved'] >= ticks - 1
                        and fields['cuts'] == fields['duplicates'] == fields['held'] == 0,
                        f'{name} continuous swipe interrupted: {summary}')
            if scene == 'oil':
                require('MOTION turns=0 fractional=0' in lines
                        and any(l.startswith('CUT tick=3824 ') for l in lines)
                        and any(l.startswith('CUT tick=3842 ') for l in lines),
                        f'{name} cinematic cut guard lost: {summary}')
        print(name, summary, flush=True)
    # Include all observed guest events plus the end framebuffer and snapshots.
    evidence = [line for line in lines if line.startswith(
        ('DROP t=', 'STAMP ', 'INPUT ', 'oilMs ', 'SESSION ', 'PASS GLES2 '))]
    evidence.append(hashlib.sha256(frame.read_bytes()).hexdigest())
    evidence += [(p.name, hashlib.sha256(p.read_bytes()).hexdigest())
                 for p in sorted(profile.glob('slot[0-3]'))]
    if bench:
        return evidence, stats, tuple(fields[k] for k in ('cuts', 'skips', 'held', 'originals', 'ambiguous'))
    return evidence


def benchmark(args, run):
    # Run one process at a time. Compare complete guest evidence before reporting timing.
    for scene in (['drop', 'oil'] if args.profile else ['drop']):
        order = ['legacy', 'packed', 'gpu', 'audit']
        if scene == 'oil':
            order.reverse()
        samples = {m: run(args.work.resolve(), args.profile, scene, 90, warp=args.warp,
                             split_above=args.split_above, bench=m) for m in order}
        evidence, original, guard = samples['legacy']
        packed = samples['packed'][1]
        for key, (events, stats, protection) in samples.items():
            require(events == evidence and guard == protection,
                    f'{scene} {key}: events, images, saves or motion guards changed')
            require(stats['raw'] == original['bytes'] == original['raw']
                    and stats['blends'] == original['blends']
                    and (key == 'legacy' or stats['bytes'] == packed['bytes'] < stats['raw']),
                    f'{scene} {key}: unexpected geometry or interpolation counts')
        print('COMPARE', scene, 'vertex savings %.1f%%' % (100 * (1 - packed['bytes']/original['raw'])),
              'window ms/tick', {m: round(s['wallUs']/s['ticks']/1000, 3)
                                 for m, (_, s, _) in samples.items()}, flush=True)
    print('PASS serial capture benchmark, GPU slots, guest events, saves and final pixels')


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('work', type=Path)
    parser.add_argument('--profile', type=Path)
    parser.add_argument('--control-repeats', type=int, default=0)
    parser.add_argument('--warp', action='store_true')
    parser.add_argument('--benchmark', action='store_true')
    parser.add_argument('--live-draw', action='store_true')
    parser.add_argument('--direct60', action='store_true')
    parser.add_argument('--direct-size', default='2436x1120',
                        choices=['2560x1440','1991x1120','2436x1120','2400x1080'])
    parser.add_argument('--shake-4k', action='store_true')
    parser.add_argument('--trace-cpu', action='store_true')
    parser.add_argument('--jit-study', action='store_true')
    parser.add_argument('--warm-study', action='store_true')
    parser.add_argument('--split-above', type=int, default=0)
    parser.add_argument('--flush-above', type=int, default=0)
    parser.add_argument('--trace-draw', type=int, default=-1)
    args = parser.parse_args()
    require(0 <= args.flush_above <= 4_000_000, 'Invalid flush threshold')
    run = partial(replay, flush_above=args.flush_above)
    if args.direct60:
        require(args.profile and not args.live_draw, 'Direct60 requires a test profile')
        for scene in ('drop', 'oil'):
            probe = partial(run, args.work.resolve(), args.profile, scene, 0, direct=args.direct_size)
            require(probe() == probe(pause=True), f'{scene} pause changed events, audio, saves or final pixels')
            print('PASS direct 60 Hz', args.direct_size, scene, 'resume, events, audio, saves and final pixels', flush=True)
        return
    if args.shake_4k:
        require(args.live_draw and args.profile, '4K cut test requires a live build and oilrig profile')
        probe = partial(run, args.work.resolve(), args.profile, 'oil', 0, warp=args.warp, uhd=True)
        require(probe(live='control') == probe(live='parallel-shake'),
                '4K cuts changed guest events, final pixels or saves')
        print('PASS 4K cut recovery, 152 weapon comparisons, guest events, final pixels and saves')
        require(probe(live='walk-control') == probe(live='parallel-walk'),
                '4K walk changed guest events, final pixels or saves')
        print('PASS 4K walk and fire with induced shake, guest events, final pixels and saves')
        return
    if args.live_draw:
        run(args.work.resolve(), args.profile, 'drop', 0, live='parallel-failure', warp=args.warp)
        for scene in (['drop', 'oil'] if args.profile else ['drop']):
            with ThreadPoolExecutor(max_workers=2) as pool:
                cases = ['control', 'parallel', 'live', 'parallel-reordered'] + (['parallel-switch', 'switch', 'parallel-shake'] if scene == 'oil' else [])
                if args.warp:
                    cases.append('reference')
                jobs = [pool.submit(run, args.work.resolve(), args.profile, scene, 0, live=v, warp=args.warp)
                        for v in cases]
                expected = jobs[0].result()
                for kind, job in zip(cases[1:], jobs[1:]):
                    actual = job.result()
                    if kind in ('parallel-reordered', 'parallel-shake'):
                        # The guest can issue a different number of state calls
                        # when slot indices change. Compare every other record.
                        def semantic(records):
                            return [r for r in records if not (isinstance(r, str) and r.startswith('PASS GLES2 '))]
                        require(semantic(actual) == semantic(expected), f'{scene} reordered presentation diverged')
                    else:
                        require(actual == expected, f'{scene} live presentation diverged')
                if args.warp:
                    def pixels(kind):
                        log = args.work / f'{scene}-baseline-{kind}.log'
                        return [l for l in log.read_text(errors='replace').splitlines() if l.startswith('PIX ')]
                    actual = pixels('live')
                    require(len(actual) >= 180 and actual == pixels('reference') == pixels('parallel') == pixels('parallel-reordered'),
                            f'{scene} submitted view hashes or timestamps changed')
                    print('PASS', scene, len(actual), 'matched software-rendered views')
        print('PASS live presentation timestamps, input, audio events, saves and final pixels')
        return
    print('Requested backend', 'WARP' if args.warp else 'default',
          'split above', args.split_above or 'off', flush=True)
    require(not args.split_above or 128 <= args.split_above <= 4_000_000, 'Invalid split threshold')
    require(0 <= args.control_repeats <= 128, 'Expected 0 to 128 repeats')
    require(-1 <= args.trace_draw <= 8192 and (args.trace_draw < 0 or args.control_repeats),
            'Trace draw requires a control probe')
    if args.profile:
        require(any(args.profile.glob('slot[0-3]')), 'Expected desktop oilrig test slots')
    if args.warm_study:
        from jit_study import warm_study
        warm_study(args, run)
        return
    if args.jit_study:
        from jit_study import study
        study(args, run)
        return
    if args.trace_cpu:
        require(not args.benchmark and not args.control_repeats, 'Separate CPU timing run required')
        scene = 'oil' if args.profile else 'drop'
        work = args.work.resolve()
        opts = dict(warp=args.warp, split_above=args.split_above)
        baseline_events = run(work, args.profile, scene, 0, **opts)
        events, _, _ = run(work, args.profile, scene, 90, bench='gpu', **opts)
        require(events == baseline_events, 'CPU timing changed playback evidence')
        lines = (work / f'{scene}-90-gpu.log').read_text(encoding='utf-8', errors='replace').splitlines()
        cpu = {int(m[1]): l for l in lines if (m := re.match(r'CPU tick=(\d+) ', l))}
        require(cpu, 'No CPU profile samples')
        for line in lines:
            if match := re.match(r'SLOW tick=(\d+) ', line):
                print(line, cpu.get(int(match[1]), 'runUs<10000'))
        print('PASS CPU timing, events, saves and final pixels')
        return
    if args.benchmark:
        require(not args.control_repeats, 'Benchmark and repeated control are separate modes')
        benchmark(args, run)
        return
    cases = [('drop', h) for h in (0, 90, 72, 89)] + [('fault', 90)]
    if args.profile:
        cases += [('oil', 0), ('oil', 90), ('intro', 90), ('sweep', 90)]
    if args.control_repeats:
        cases = [('drop', 60)]
        if args.profile:
            cases += [('intro', 60), ('intro-tail', 60), ('intro-3412', 60)]
    errors = []
    with ThreadPoolExecutor(max_workers=2) as pool:
        jobs = {(scene, hz): pool.submit(run, args.work.resolve(), args.profile, scene, hz,
                                         args.control_repeats, args.warp, args.trace_draw, args.split_above)
                for scene, hz in cases}
        for scene, hz in cases:
            try:
                evidence = jobs[scene, hz].result()
                if not args.control_repeats:
                    require(evidence == jobs[baseline(scene), 0].result(),
                            f'{scene} {hz}: guest events, snapshots or final pixels diverged')
            except RuntimeError as exc:
                errors.append(f'{scene} {hz}: {exc}')
    require(not errors, '\n'.join(errors))
    if args.control_repeats:
        print('PASS unmodified control repeats without interpolation')
        return
    print('PASS fixed 60 Hz, presentation timestamps, pixel controls, guest events and saves',
          'with oilrig' if args.profile else '(B04 only)')


if __name__ == '__main__':
    main()
