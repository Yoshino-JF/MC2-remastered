"""Run the offline comparison in a disposable Edge profile, with no account access."""
import argparse
import subprocess
from pathlib import Path
import tempfile
import shutil

check = """
<script>
(async()=>{
 for(const s of ['rifle','burst'])for(const m of ['all','panel','body']){
  $(s).click();$(m).click();
  for(const id of ['before','after']){
   const el=$(id);
   if(!el.complete)await new Promise((ok,bad)=>{el.onload=ok;el.onerror=()=>bad(Error(el.src))});
   if(el.naturalWidth!==1830||el.naturalHeight!==1200||!el.src.endsWith(s+'-'+choices[m][id==='before'?0:1]+'.png'))throw Error(el.src);
  }
  if($(s).getAttribute('aria-pressed')!=='true'||$(m).getAttribute('aria-pressed')!=='true')throw Error('switch');
 }
 $('slider').value=123;$('slider').oninput();
 if($('stage').style.getPropertyValue('--split')!=='12.3%')throw Error('slider');
 document.body.textContent='VIEW_PASS';
})().catch(e=>{document.body.textContent='VIEW_FAIL '+e.message})
</script>"""

parser=argparse.ArgumentParser()
parser.add_argument('folder',type=Path)
variant=parser.add_mutually_exclusive_group()
variant.add_argument('--rail',action='store_true')
variant.add_argument('--finish',action='store_true')
variant.add_argument('--body',action='store_true')
variant.add_argument('--wear',action='store_true')
parser.add_argument('--edge',default='C:/Program Files (x86)/Microsoft/Edge/Application/msedge.exe')
args=parser.parse_args()
if args.rail or args.finish or args.body or args.wear:
    check = """
<script>
(async()=>{
 const finish=!!$('hood'),wear=!!$('cuff'),body=!!$('guard')||wear;
 const sizes=wear?{pair:[1280,880],metal:[1280,440],cuff:[1280,440]}:
   body?{pair:[1480,920],guard:[920,500],receiver:[1340,580],palm:[1040,760]}:
   {pair:[1560,560],hood:[1400,790],ring:[960,520],plate:[1720,340]};
 const modes=wear?['both','metal','cuff','slide']:body?['both','guard','receiver','palm','slide']:finish?['hood','ring','plate','slide']:['both','slide'];
 for(const s of ['burst','rifle'])for(const mode of modes){
  $(s).click();$(mode).click();
  if($('compare').hidden!==(mode==='slide')||$('sliderView').hidden!==(mode!=='slide'))throw Error('layout');
  const part=body?(['both','slide'].includes(mode)?'pair':mode):finish?(mode==='slide'?'hood':mode):'pair';
  if(body&&(!$('note').textContent||$(mode).getAttribute('aria-pressed')!=='true'))throw Error('mode label');
  for(const [id,key] of [['pair',part],['old','0'],['new','1']]){
   const el=$(id);
   if(!el.complete)await new Promise((ok,bad)=>{el.onload=ok;el.onerror=()=>bad(Error(el.src))});
   const [w,h]=id==='pair'?sizes[part]:[body?1540:1360,1120];
   if(!el.src.endsWith(s+'-'+key+'.png')||el.naturalWidth!==w||el.naturalHeight!==h)throw Error(el.src);
  }
  if($('large').href!==$('pair').src)throw Error('pair link');
 }
 range.value=360;range.oninput();
 if(scene.style.getPropertyValue('--p')!=='36%')throw Error('slider');
 document.body.textContent='VIEW_PASS';
})().catch(e=>{document.body.textContent='VIEW_FAIL '+e.message})
</script>"""
with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as tmp:
    base=Path(tmp)
    for name in ['rifle','burst']:
        for mode in (['0','1','pair','metal','cuff'] if args.wear else
                     ['0','1','pair','guard','receiver','palm'] if args.body else
                     ['0','1','hood','ring','plate'] if args.finish else
                     ['0','1','pair'] if args.rail else ['sharp2','panel2','material2']):
            shutil.copyfile(args.folder/f'{name}-{mode}.png',base/f'{name}-{mode}.png')
    page=base/'check.html'
    page.write_text((args.folder/'index.html').read_text(encoding='utf-8').replace('</html>',check+'</html>'),encoding='utf-8')
    result=subprocess.run([args.edge,'--headless','--disable-gpu','--disable-background-networking',
            '--disable-extensions','--no-first-run','--no-default-browser-check','--virtual-time-budget=8000',
            '--user-data-dir='+str(base/'profile'),'--dump-dom',page.as_uri()],
            capture_output=True,timeout=45,check=True)
    if b'<body>VIEW_PASS</body>' not in result.stdout:
        raise RuntimeError(result.stdout[-300:],result.stderr[-150:])
    print('PASS wear scenes, three comparisons, ten images and slider' if args.wear else
          'PASS body scenes, four comparisons, twelve images and slider' if args.body else
          'PASS finish scenes, three details, ten images and slider' if args.finish else
          'PASS rail scenes, side-by-side, six images and slider' if args.rail else
          'PASS two scenes, three comparisons, six UHD crops and slider')
