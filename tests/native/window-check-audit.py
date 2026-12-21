"""Audit the private window APK and the short candidate's device lifecycle log."""
from pathlib import Path
import hashlib
import re
import sys
from zipfile import ZipFile


def require(value, message):
    if not value:
        raise ValueError(message)


def digest(file):
    return hashlib.sha256(file.read_bytes()).hexdigest().upper()


def audit(apk, folder, controls=False):
    mode, work, sha = (folder/'mode.txt').read_text().split()
    require(mode == 'lifecycle-short', 'expected short lifecycle test')
    normal = Path('out/MC2-Runner-v0.8.1-short.apk')
    require(digest(normal) == sha == digest(Path('out',work,'runner.apk')), 'candidate changed')
    name = re.fullmatch('cache-lab-([a-f0-9]{32})', apk.parent.name)
    require(name, 'not a private test workspace')
    tag = ('rd-window-'+name[1]).encode()
    with ZipFile(apk) as z, ZipFile(normal) as ref:
        expected={'AndroidManifest.xml','resources.arsc','classes.dex','assets/index.html','assets/cache-lab.js',
                  'lib/arm64-v8a/libretro_cpu.so','lib/arm64-v8a/libretro_preview.so'}
        payload = [k for k in z.namelist() if not k.startswith('META-INF/')]
        require(len(payload)==len(expected) and set(payload)==expected,'unexpected test payload')
        for item in ['lib/arm64-v8a/libretro_cpu.so','assets/cache-lab.js']:
            require(z.read(item)==ref.read(item), 'not the candidate '+item)
        preview='lib/arm64-v8a/libretro_preview.so'
        if controls:
            require(z.read(preview)==(apk.parent/preview).read_bytes() and
                    b'controls enabled=' in z.read(preview) and b'RD_TOUCH' not in z.read(preview),'unexpected controls renderer')
            for marker in (b'clearTrial',b'enlarged',b'deleteSharedPreferences',b'RDWindow'):
                require(marker in z.read('classes.dex'),'missing private bridge marker')
            html = z.read('assets/index.html')
            require(any(x in html for x in (b'let preset=0;', b'let enlarged=false;', b'controls.checked=false;')),'not original by default')
        else:
            require(z.read(preview)==ref.read(preview),'not the candidate '+preview)
        require(z.read('lib/arm64-v8a/libretro_cpu.so')==(folder/'libretro_cpu.so').read_bytes(), 'CPU mismatch')
        dex = z.read('classes.dex')
        for old in [b'profiles/mc2-105',b'rd-live',b'rd-textures',b'TextureMenu']:
            require(old not in dex, 'normal application path found')
        for marker in [tag,b'0.8.1-window [short]',b'pollFrame',b'hudPlacement',b'hudScale',b'hudAnchor']:
            require(marker in dex, 'missing test marker '+repr(marker))
        html = z.read('assets/index.html')
        require(b'checkCachedLibrary' in html and b'importGame' not in html and b'type="file"' not in html,
                'launcher allows import')
        require('input.start(true)' in (apk.parent/'PreviewBridge.java').read_text('utf8'), 'not cache-only')
        require('context.getCacheDir(),"'+tag.decode()+'"' in (apk.parent/'Preview.java').read_text('utf8'),
                'profile not isolated')
    print('PASS', 'controls host and short CPU' if controls else 'exact native libraries',
          'isolated profile and HUD settings, no import or texture UI')
    text=(folder/'live.log').read_text()
    def rows(prefix):
        return [dict(re.findall(r'\b(\w+)=(\S+)',s)) for s in text.splitlines() if s.startswith(prefix+' ')]
    runs=rows('RD_LIFE')
    require([s['pass'] for s in runs]==list('01234'), 'incomplete lifecycle test')
    for r, frames, pauses, opens, touches in zip(runs,[2375,2375,0,300,2375],[0,9,1,1,0],[1,10,1,1,1],[6,6,0,2,6]):
        require(r['guest']==r['errors']=='0' and r['seen']==r['frames']==str(frames), 'guest error')
        require(r['suspends']==r['resumes']==str(pauses) and r['touches']==str(touches), 'pause/input mismatch')
        require(r['opened']==r['closed']==str(opens) and (not frames or int(r['callbacks'])>0),'audio lifetime')
    for k in ['hash','ticks','calls','read']:
        require(len({runs[i][k] for i in (0,1,4)})==1, 'replay drift: '+k)
    failures=[s for s in text.splitlines() if 'FAIL' in s]
    require(len(failures)==1 and failures[0].startswith('RD_RESULT pass=2 FAIL no visible frame draws=0 '),
            'unexpected readback failure')
    require('PASS lifecycle reference, nine resumes, two suspended exits and fresh replay' in text,'missing completion')
    print('PASS lifecycle 5 sessions, 9 resumes, 2 suspended exits, 14 AAudio starts/closes, stable final hash',runs[0]['hash'])


if __name__=='__main__':
    require(sys.argv[3:] in ([],['--controls']), 'unexpected options')
    audit(Path(sys.argv[1]),Path(sys.argv[2]),bool(sys.argv[3:]))

