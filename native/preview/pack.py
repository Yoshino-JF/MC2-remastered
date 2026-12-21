"""Index local game data and Vorbis audio. Only metadata goes in the launcher."""
from pathlib import Path
import zipfile, json, hashlib
out=Path('out/rd-preview')
out.mkdir(parents=True,exist_ok=True)
prefix='GloftBPHP/'
formats=('.pak','.array','.bin','.header','.bar','.ttf','.swf','.ogg')
plan=[]
digest=hashlib.sha256()
with zipfile.ZipFile('input/mc2-105.zip') as z, (out/'sample.bin').open('wb') as output:
    for key in sorted(name for name in z.namelist() if name.startswith(prefix) and name.endswith(formats)):
        entry=z.getinfo(key)
        plan.append([key,entry.file_size,0,entry.file_size,output.tell()])
        with z.open(entry) as f:
            while data:=f.read(1024*1024):
                output.write(data)
                digest.update(data)
size=(out/'sample.bin').stat().st_size
if size!=328343510 or digest.hexdigest()!='1250b2ec0e146513dc1819b7a3e161425614d77d18c678182b44ee1b5aff633f':
    raise ValueError('Unexpected MC2 data revision. Check inputs before building.')
(out/'ranges.tsv').write_text(''.join('\t'.join(map(str,row))+'\n' for row in plan),encoding='utf8')
(out/'ranges.js').write_text('export const ranges='+json.dumps(plan)+';\n',encoding='utf8')
(out/'PreviewPlan.java').write_text('package local.retrodroid.lab;\nfinal class PreviewPlan {static final int SIZE='+str(size)+';static final String SHA="'+digest.hexdigest()+'";}\n',encoding='utf8')
print('read plan',len(plan),'ranges',size,'bytes',digest.hexdigest())
