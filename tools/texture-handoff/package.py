"""Build only the allowlisted collaboration materials, never the user's game files."""
from pathlib import Path
import hashlib,json,zipfile
HERE=Path(__file__).resolve().parent
ROOT=HERE.parents[1]
OUT=ROOT/'out'
NAME='MC2-Texture-Pilot-v1'
rows=json.loads((HERE/'tasks.json').read_text(encoding='utf8'))
assert len(rows)==12 and len({r['sha256'] for r in rows})==12
assigned=[r for r in rows if r['owner']=='B']
assert [r['id'] for r in assigned]==[f'B{i:02}' for i in range(3,10)]
art=ROOT/'tests/native/ai-sight'
files={name:(HERE/name).read_bytes() for name in [
    'README.md','tasks.json','work.py','examples/B01-source.png','examples/B02-source.png',
    'examples/B01-prompt.txt','examples/B02-prompt.txt']}
for name in ['bezel-553.png','prompt-553.txt']:
    files['examples/'+name]=(art/name).read_bytes()
files['开始试制.html']=(HERE/'desk.html').read_text(encoding='utf8').replace('__TASKS__',
    json.dumps(rows,ensure_ascii=False).replace('<',r'\u003c')).encode()
files['return/放置同名PNG和JSON.txt']='仅放自己的候选稿和真实工单。运行 work.py pack B03 后只回传生成的 ZIP。\n'.encode()
files['examples/B03-template.json']=(json.dumps(dict(id='B03',base=assigned[0]['sha256'],active_s=0,
    wait_s=0,machine_s=0,attempts=0,reference='',method='',review='',risk=''),indent=2)+'\n').encode()
files['SHA256SUMS.txt']=''.join(hashlib.sha256(v).hexdigest()+'  '+k+'\n' for k,v in sorted(files.items())).encode()
dest=OUT/(NAME+'.zip')
with zipfile.ZipFile(dest,'w',zipfile.ZIP_DEFLATED) as z:
    for name,content in sorted(files.items()):
        info=zipfile.ZipInfo(NAME+'/'+name,(2026,12,18,0,0,0))
        z.writestr(info,content,compress_type=zipfile.ZIP_DEFLATED)
with zipfile.ZipFile(dest) as z:
    assert len(z.namelist())==len(files) and z.testzip() is None
    for k,b in files.items(): assert z.read(NAME+'/'+k)==b
print(dest,len(files),dest.stat().st_size,hashlib.sha256(dest.read_bytes()).hexdigest())
