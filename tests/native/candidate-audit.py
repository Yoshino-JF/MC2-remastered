"""Check isolated candidate APKs against the installed baseline and compare ABBA runs."""
import hashlib
from pathlib import Path
import re
import sys
from zipfile import ZipFile

def require(condition, detail):
    if not condition:
        raise ValueError(detail)

def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest().upper()

def entries(path):
    with ZipFile(path) as z:
        require(len(z.namelist()) == len(set(z.namelist())), 'duplicate APK entry')
        return {key: z.read(key) for key in z.namelist()}

def packages():
    baseline = Path('out/MC2-Runner-v0.8.0-native.apk')
    require(digest(baseline) == '29C1D464189ABF791A7386E4B32B5D53D7B68BF7DDCD99FC6FC9716244FCD2CA', 'baseline changed')
    original = entries(baseline)
    cpu = 'lib/arm64-v8a/libretro_cpu.so'
    preview = 'lib/arm64-v8a/libretro_preview.so'
    variants = {}
    for mode in ['fallback', 'short']:
        path = Path('out/MC2-Runner-v0.8.1-' + mode + '.apk')
        app = entries(path)
        require(app.keys() == original.keys(), 'unexpected payload')
        for key, value in original.items():
            if key == 'assets/index.html':
                require(app[key] == value.replace(b'0.8.0', b'0.8.1'), 'unexpected launcher change')
            elif key not in [cpu, preview, 'classes.dex', 'AndroidManifest.xml'] and not key.startswith('META-INF/'):
                require(app[key] == value, 'unexpected change to ' + key)
        require(f'0.8.1 [{mode}]'.encode() in app['classes.dex'], 'version label')
        for marker in [b'RD_PAIR_END', b'RD_LOAD ', b'rd_compare_count', b'RD_CANDIDATE', b'RD_TIMES ']:
            require(all(marker not in app[key] for key in [cpu, preview, 'classes.dex']), 'probe in candidate')
        for key in [cpu, preview]:
            require((b'rd_bind_compare' in app[key]) == (mode == 'short'), 'compare binding')
        if mode == 'fallback':
            require(app[cpu] == original[cpu], 'fallback CPU differs from stable build')
        variants[mode] = path, app
    require(variants['short'][1]['AndroidManifest.xml'] == variants['fallback'][1]['AndroidManifest.xml'], 'different manifests')
    print('PASS package inventory, labels, compare ABI, fallback CPU and no diagnostic markers')
    return variants

def bench(dirs, variants):
    require(len(dirs) in (4, 5) and len({d.resolve() for d in dirs}) == len(dirs), 'need four distinct ABBA captures and optional boundary control')
    reference = {}
    sums, bursts = [], []
    for folder, expected in zip(dirs, ['fallback', 'short', 'short', 'fallback', 'boundary']):
        mode, work, sha = (folder / 'mode.txt').read_text().split()
        package = 'fallback' if mode == 'boundary' else mode
        require(mode == expected and sha == digest(variants[package][0]), 'wrong candidate or order')
        require(re.fullmatch('cache-lab-[a-f0-9]{32}', work) and digest(Path('out', work, 'runner.apk')) == sha, 'workspace mismatch')
        cpu = (folder/'libretro_cpu.so').read_bytes()
        if mode == 'boundary':
            require(cpu == Path('out', work, 'cpu-boundary/libretro_cpu.so').read_bytes(), 'boundary CPU mismatch')
            require(b'rd_bind_compare' not in cpu and cpu != variants['fallback'][1]['lib/arm64-v8a/libretro_cpu.so'], 'bad control')
        else:
            require(cpu == variants[mode][1]['lib/arm64-v8a/libretro_cpu.so'], 'CPU mismatch')
        lines = (folder/'live.log').read_text().splitlines()
        rows = [s for s in lines if s.startswith('RD_CANDIDATE ')]
        times = [s for s in lines if s.startswith('RD_TIMES ')]
        require(len(rows) == len(times) == 2, 'incomplete capture')
        totals, pair = [], []
        for i, (row, timing) in enumerate(zip(rows, times)):
            require(row.startswith(f'RD_CANDIDATE pass={i} PASS GLES2 '), row)
            fields = dict(re.findall(r'\b(\w+)=(\S+)', row))
            require(fields['frames'] == '1300' and fields['touches'] == '4' and int(fields['read']) > 65000000, 'incomplete briefing')
            require(fields['save'] == '2' and fields['writes'] == fields['missing'] == fields['errors'] == '0', 'profile or audio')
            require(int(fields['reads']) > 0 and int(fields['decoded']) > 0 and int(fields['color_bins']) >= 32, 'empty run')
            state = row.split(' PASS GLES2 ')[1]
            require(reference.setdefault(mode, state) == state, 'divergent replay ' + row)
            require(timing.startswith('RD_TIMES first=430 '), 'unexpected sample window')
            us = list(map(int, timing.split()[2:]))
            require(len(us) == 41 and min(us) > 0, 'incomplete elapsed samples')
            totals.append(sum(us))
            # Preselected from the 1650-frame fixed-clock trace, not the two
            # slowest frames. The enclosing window includes unrelated loads.
            pair.append(sum(us[451-430:453-430]))
        sums.append(totals)
        bursts.append(pair)
        print(mode, 'frames 430-470 us', *totals, 'frames 451-452 us', *pair)
    if len(dirs) == 5:
        # Never tolerate tick drift from the same budget accounting policy.
        require(reference['boundary'] == reference['short'], 'optimized run differs from budget-only control')
        require(' ticks=1994893912 ' in reference['fallback'] and ' ticks=1994893939 ' in reference['boundary'],
                'unexpected budget delta for the pinned 1300-frame fixture')
        def without_ticks(row):
            return re.sub(r'\bticks=\d+ ', '', row)
        require(without_ticks(reference['fallback']) == without_ticks(reference['short']), 'non-clock divergence from fallback')
        print('PASS boundary-only == short including ticks. Raw fallback ticks:',
              re.search(r'ticks=(\d+)', reference['fallback'])[1])
    else:
        require(reference['fallback'] == reference['short'], 'different reports, run the boundary-only control')
    print('PASS matching rendered output and counters excluding raw fallback ticks:', reference['short'])
    for group, rows in [('430-470', sums), ('451-452', bursts)]:
        for i, label in enumerate(['first', 'repeat']):
            base, test = [(rows[a][i]+rows[b][i])/2000 for a,b in [(0,3),(1,2)]]
            print(f'{label} {group} {base:.2f} -> {test:.2f} ms ({100*(test/base-1):+.1f}%)')

if __name__ == '__main__':
    builds = packages()
    if len(sys.argv) > 1:
        bench([Path(arg) for arg in sys.argv[1:]], builds)

