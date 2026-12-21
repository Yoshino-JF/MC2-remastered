"""Check both capture rates, coverage data and the local browser tool. No network required."""
import argparse
import json
import subprocess
import tempfile
from pathlib import Path

from atlas import ROOT, SIZE, rect, require, union, raster

CHECK = r"""
<script>
(async()=>{
 const check=(ok,why)=>{if(!ok)throw Error(why)};
 const trigger=id=>$(id).click();
 const starting=()=>check($('hits').children.length===4 && $('result').textContent.includes('4,490'),'sight');
 starting();
 trigger('conflict');
 check($('result').textContent.includes('202 个跨枪重叠')&&$('hits').children.length===6,'overlap');
 trigger('pistol');
 check($('hits').children.length===1&&$('hits').textContent.includes('X +512'),'offset');
 trigger('sight');
 $('mode').value='live';filter();
 check(mask.reduce((n,v)=>n+!!v,0)>100000,'live');
 $('mode').value='all';$('model').value='weapons/m16/m16_reflex_low.bdae';filter();
 check($('status').textContent.includes('202 个'),'hazard');
 trigger('conflict'); $('crop').checked=true;
 let url;
 HTMLAnchorElement.prototype.click=function(){url=this.href};
 async function verifyExport(count){
  url=null;trigger('export');
  check(url?.startsWith('data:image/png'),'format');
  const im=new Image();
  document.body.dataset.stage='png-'+count;
  await new Promise((resolve,reject)=>{im.onload=resolve;im.onerror=()=>reject(Error('decode'));im.src=url});
  check(im.width===1024&&im.height===1024,'dimensions');
  const c=document.createElement('canvas');c.width=c.height=1024;
  const context=c.getContext('2d');context.drawImage(im,0,0);
  const arr=context.getImageData(0,0,1024,1024).data;
  let n=0;
  for(let i=3;i<arr.length;i+=4)if(arr[i])n++;
  check(n===count,'export '+n+' expected '+count);
 }
 await verifyExport(0);$('protect').checked=false;await verifyExport(202);
 $('protect').checked=true;trigger('sight');await verifyExport(4490);
 $('crop').checked=false;await verifyExport(446221);
 $('x').value=1023;trigger('queryButton');
 check($('export').disabled,'invalid rectangle');
 trigger('reset');trigger('sight');starting();
 document.body.removeAttribute('data-stage');document.body.textContent='A01_BROWSER_PASS';
})().catch(e=>{document.body.removeAttribute('data-stage');document.body.textContent='A01_BROWSER_FAIL '+e.message})
</script>
"""


def verify(out, edge):
    db = json.loads((out/'atlas.json').read_text(encoding='utf-8'))
    require(db['models'] == 18 and db['meshes'] == 54, 'unexpected model count')
    families = {}
    rates = set()
    hits = set()
    for r in db['records']:
        parts = []
        for p in r['parts']:
            buf = bytearray(SIZE*SIZE)
            a = p['spans']
            for start, end in zip(a[::2], a[1::2], strict=True):
                require(0 <= start < end <= len(buf), p['node'])
                buf[start:end] = b'\1'*(end-start)
            require(buf.count(1) == p['texels'], p['node'])
            parts.append(int.from_bytes(buf, 'little'))
        bits = union(parts)
        f = r['family']
        families[f] = families.get(f, 0) | bits
        require(bits.bit_count() == r['texels'], r['mesh'])
        if bits & rect(*db['sight']):
            hits.add(r['path'])
        for e in r['events']:
            rates.add((e['scene'], e['hz']))
            require(e['texels'] == r['texels'], 'coverage')
            require(r['dx'] == (512 if e['scene'] == 'prison' else 0), 'shift')
    require(len(hits) == 4 and all('m16' in p and 'reflex' in p for p in hits), hits)
    require(union(families.values()).bit_count() == 446423, 'union')
    require(families['m9'] & families['m16'] == rect(256, 664, 2, 101), 'conflict')
    require(rates == {(s, h) for s in ('prison', 'oilrig') for h in (60, 90)}, rates)
    uv = [(0, 0), (1, 0), (1, 1), (1, 1), (0, 1), (0, 0)]
    require(raster(uv, ['a', 'b'], 0)[1]['a'].bit_count() > 0, 'triangle')
    require(union(raster(uv, ['a', 'b'], 512)[1].values()) == rect(512, 0, 512, 1024), 'clip')
    print('PASS occupancy, parts, sharing, UV translation, two scenes at 60/90 Hz')
    with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as work:
        test = Path(work)/'test.html'
        html = (out/'index.html').read_text(encoding='utf-8')
        test.write_text(html.replace('<button>查询', '<button id="queryButton">查询')
                        .replace('</html>', CHECK+'</html>'), encoding='utf-8')
        result = subprocess.run([edge, '--headless', '--disable-gpu', '--no-first-run',
            '--disable-extensions', '--disable-background-networking', '--no-default-browser-check',
            '--user-data-dir='+str(Path(work)/'profile'), '--virtual-time-budget=8000',
            '--dump-dom', test.as_uri()], capture_output=True, timeout=45, check=True)
        if b'<body>A01_BROWSER_PASS</body>' not in result.stdout:
            raise RuntimeError(result.stdout.split(b'<body')[-1][:130], result.stdout[-160:], result.stderr[-250:])
        print('PASS Edge presets, filters, exclusions, invalid bounds, 4 decoded PNG exports')


if __name__ == '__main__':
    ap = argparse.ArgumentParser()
    ap.add_argument('--out', type=Path, default=ROOT/'out/a01-uv')
    ap.add_argument('--edge', default='C:/Program Files (x86)/Microsoft/Edge/Application/msedge.exe')
    args = ap.parse_args()
    verify(args.out, args.edge)
