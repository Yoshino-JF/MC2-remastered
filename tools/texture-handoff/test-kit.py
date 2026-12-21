"""Black-box checks on a fresh extracted kit. Uses only a self-created RGB QA fixture."""
import json, zipfile, time, subprocess, sys, tempfile
from pathlib import Path
root=Path(__file__).resolve().parents[2]
out=root/'out';name='MC2-Texture-Pilot-v1'
qa=out/'texture-collab-trial'
with tempfile.TemporaryDirectory(dir=qa) as folder:
    kit=Path(folder)/name
    with zipfile.ZipFile(out/(name+'.zip')) as z:z.extractall(folder)
    def run(*args,ok=True):
        start=time.perf_counter()
        p=subprocess.run([sys.executable,'-X','utf8',str(kit/'work.py'),*args],cwd=folder,capture_output=True,encoding='utf8')
        assert (p.returncode==0)==ok,(args,p.stdout,p.stderr)
        print(args,round(time.perf_counter()-start,3),p.stdout.splitlines()[-1] if ok else p.stderr.strip()[:85])
    run('verify')
    card=json.loads((kit/'examples/B03-template.json').read_text())
    card.update(active_s=1,attempts=1,reference='QA synthetic',method='QA fixture',review='QA only',risk='not a pilot submission')
    d=kit/'return';image=d/'B03.png';ticket=d/'B03.json'
    ticket.write_text(json.dumps(card))
    test=(qa/'qa-opaque.png').read_bytes()
    image.write_bytes(test)
    (d/'do-not-include.txt').write_text('test')
    run('check','B03')
    run('pack','B03')
    with zipfile.ZipFile(next(kit.glob('MC2-return*.zip'))) as z:
        assert sorted(z.namelist())==['B03.json','B03.png']
        assert z.read('B03.png')==test and z.read('B03.json')==ticket.read_bytes()
    run('pack','A01',ok=False)
    run('check','B03','B03',ok=False)
    run('check','B09',ok=False)
    image.write_bytes((qa/'B02.png').read_bytes())
    run('check','B03',ok=False)
    bad=bytearray(test);bad[-20]^=1;image.write_bytes(bad)
    run('check','B03',ok=False)
    image.write_bytes(test)
    ticket.write_text(json.dumps(dict(card,id='B04')))
    run('check','B03',ok=False)
    ticket.write_text(json.dumps(dict(card,active_s=0)))
    run('check','B03',ok=False)
    (kit/'README.md').write_text('changed')
    run('verify',ok=False)
    print('PASS verify, check, pack, ZIP allowlist and eight rejection cases')
