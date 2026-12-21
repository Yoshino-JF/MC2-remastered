import http from 'node:http';
import fs from 'node:fs';
import path from 'node:path';
import {spawn} from 'node:child_process';
import {randomUUID} from 'node:crypto';
import {fileURLToPath,pathToFileURL} from 'node:url';
import {Readable} from 'node:stream';
import {pipeline} from 'node:stream/promises';
process.chdir(fileURLToPath(new URL('.', import.meta.url)));
const assets = path.resolve(process.argv[2], 'assets');
const capture=process.argv.includes('--native-capture');
const windows=[];
const fixtureCache=new Map();
if(capture){
  const {importGame}=await import(pathToFileURL(path.join(assets,'local-game.js')));
  globalThis.caches={open:async()=>({
    delete:key=>fixtureCache.delete(String(key)),
    put:async(key,response)=>fixtureCache.set(String(key),await response.blob())
  })};
  await importGame(await fs.openAsBlob('input/mc2-105.apk'),await fs.openAsBlob('input/mc2-105.zip'),
                   'https://appassets.androidplatform.net/game/',()=>{});
}
const profile = fs.mkdtempSync(path.resolve('.tools/tmp/edge-mc2-'));
const key = randomUUID();
// Only explicit render/match checks use this harness. Never expose archive URLs to a browser.
async function* testDocument(html, reuse) {
  const [before,after]=html.split('<head>');
  yield before+'<head><base href="/"><script>'+test+'</script>';
  if(capture){
    for(const [url,blob] of fixtureCache){
      const name=JSON.stringify(new URL(url).pathname);
      yield '<script>window.tmp=new Uint8Array('+blob.size+');blobs.set(location.origin+'+name+',tmp);document.currentScript.remove()</script>';
      for(let off=0;off<blob.size;off+=768*1024){
        const part=Buffer.from(await blob.slice(off,off+768*1024).arrayBuffer());
        yield '<script>tmp.set(Uint8Array.fromBase64("'+part.toString('base64')+'"),'+off+');document.currentScript.remove()</script>';
      }
    }
  }else if(!reuse) {
    yield '<script>window.fixture={apk:[],zip:[]}</script>';
    for(const ext of ['apk','zip']) {
      const input=fs.createReadStream('input/mc2-105.'+ext,{highWaterMark:768*1024});
      for await(const part of input) {
        yield '<script>window.fixture.'+ext+'.push(Uint8Array.fromBase64("'+part.toString('base64')+'"));document.currentScript.remove()</script>';
      }
    }
  }
  yield after;
}
const browser = 'C:/Program Files (x86)/Microsoft/Edge/Application/msedge.exe';
const test = String.raw`
const report=(s)=>fetch('/KEY/report',{method:'POST',body:s});
const capture=${capture};
// The disposable capture profile can lack disk cache quota for the largest PAK.
// Keep fixture blobs in this page and structured-clone references to the worker.
const blobs=new Map();
if(capture){
  window.caches.open=async()=>({
    delete:key=>blobs.delete(String(key)),
    put:async(key,r)=>blobs.set(String(key),await r.blob()),
    match:async key=>blobs.has(String(key))?new Response(blobs.get(String(key))):undefined
  });
  const original=window.fetch.bind(window);
  window.fetch=(key,...args)=>blobs.has(String(key))?Promise.resolve(new Response(blobs.get(String(key)))):original(key,...args);
}
let phase=0,intervals=0;
function driveCapture(m){
  if(m.type==='log' && m.text.startsWith('RD1 ')){
    fetch('/KEY/window',{method:'POST',body:m.text});
  }
  if(m.type!=='stats')return;
  const tap=(x,y)=>{
    const send=action=>player.postMessage({type:'touch',x,y,id:0,action});
    send(1);setTimeout(()=>send(0),92);
    intervals=0;phase++;
  };
  intervals++;
  if(phase===0&&intervals>=3)tap(402,232);
  else if(phase===1&&intervals>=3)tap(692,121);
  else if(phase===2&&intervals>=2)tap(720,177);
  else if(phase===3&&m.icount>1400000000&&m.draws===13)tap(714,429);
  else if(phase>=4&&phase<10) m.draws===13?tap(714,429):tap(740,24);
}
addEventListener('error',e=>report('FAIL '+e.message));
addEventListener('unhandledrejection',e=>report('FAIL '+String(e.reason)));
const match=location.search.includes('matchTest');
const second=location.search.includes('reuse');
let registered=0, complete=new Set(), player, hostLive=false, botLive=false;
const NativeWorker=Worker;
window.Worker=class extends NativeWorker {
  postMessage(m,...rest){
    if(capture&&m.type==='start')m.replayBlobs=blobs;
    return super.postMessage(m,...rest);
  }
  constructor(...args) {
    super(...args);
    const seat=++registered;
    if(seat===1)player=this;
    let ticks=0, drawn=false;
    this.addEventListener('error',e=>report('FAIL worker '+e.message));
    this.addEventListener('message',({data:m})=>{
      if(m.type==='ready'){drawn=true;report('READY first GL draw seat '+seat);}
      if(m.type==='fatal') report('FAIL '+m.text);
      if(m.type==='status') report('STATUS '+m.text);
      if(capture)return driveCapture(m);
      if(match){
        if(m.type==='hudlayout' && seat===1)hostLive=m.rects.some(r=>r.name==='Thumbstick_camera');
        if(m.type==='pilot-state' && seat===2)botLive=m.active;
        if(botLive&&hostLive&&m.type==='stats'&&seat===2&&m.draws>0&&++ticks===3)
          report('PASS game HUD on player, second seat joined over virtual LAN, bot active');
        return;
      }
      if(drawn && m.type==='stats' && m.draws>0 && !document.querySelector('#setup')){
        if(++ticks===3){
          complete.add(seat);report('DRAW seat '+seat+' 3 intervals');
          if(second && complete.size===2) {
            const swap=document.getElementById('swap');swap.click();
            if(getComputedStyle(document.querySelector('#guest')).visibility!=='visible')return report('FAIL guest switch');
            swap.click();
            if(getComputedStyle(document.querySelector('#guest')).visibility!=='hidden')return report('FAIL player switch');
            report('PASS cached startup, dual rendering and seat switching');
          }
          else if(!second)
            report('RELOAD without files').then(()=>location.replace(location.href+'&reuse'));
        }
      }
    });
  }
};
addEventListener('load',async()=>{
  const status=document.querySelector('#status');
  new MutationObserver(()=>{if(status.style.display==='block' && status.textContent) report('FAIL '+status.textContent)}).observe(status,{childList:true,attributes:true});
  if(second){
    const mode=document.getElementById('mode');mode.value='practice';mode.onchange();
    const c=await caches.open('mc2-local-game-v1');
    const response=await c.match(new URL('/game/manifest.json',location.href).href);
    if(!response) throw Error('No cached manifest');
    const keys=Object.keys(await response.json());
    report('CACHE entries='+keys.length+' PAKs='+keys.filter(x=>x.endsWith('.pak')).length);
    if(!keys.includes('GloftBPHP/data/3d.pak')) throw Error('No 3d.pak');
  } else if(!capture) for(const [id,ext] of [['apk','apk'],['data-zip','zip']]){
    const dt=new DataTransfer();
    const file=new File(window.fixture[ext],'input.'+ext);
    delete window.fixture[ext];
    dt.items.add(file);
    document.getElementById(id).files=dt.files;
  }
  report(second?'REUSE no files selected':'IMPORT selected');
  document.getElementById('start').click();
  if(match){
    const read=(await import('/lobby.js')).reader(document.getElementById('screen'));
    let due=0,last='',count=0;
    const checks=setInterval(()=>{
      if(hostLive&&botLive){clearInterval(checks);return;}
      if(document.getElementById('setup')||performance.now()<due)return;
      const current=read();
      if(last!==current){last=current;count=0;return;}
      if(!current||count++>6)return;
      due=performance.now()+1600;
      if(current==='multi'){
        const btn=document.getElementById('practice-entry');
        if(btn&&!btn.hidden){report('UI practice entry');btn.click();}
        return;
      }
      const point={title:[400,230],main:[679,184],wifi:[681,111],create:[632,438],loadout:[650,432]}[current];
      if(!point)return;
      report('UI '+current);
      const tap=action=>player.postMessage({type:'touch',id:0,x:point[0],y:point[1],action});
      tap(1);setTimeout(()=>tap(0),125);
    },320);
  }
});
`.replaceAll('KEY',key);
let child, timer, done=false;
function finish(success) {
  if(done) return;
  done=true;
  clearTimeout(timer);
  server.close();
  server.closeAllConnections();
  if(child && child.exitCode===null) child.kill();
  process.exitCode=success ? 0 : 1;
}
const server=http.createServer((req,res)=>{
  const url=new URL(req.url,'http://127.0.0.1');
  const p=url.pathname;
  if(req.headers.host!=='127.0.0.1:'+server.address().port){ res.writeHead(403).end();return; }
  if(capture && p==='/'+key+'/window' && req.method==='POST'){
    let s='';
    req.on('data',chunk=>{if(s.length<60000)s+=chunk});
    req.on('end',()=>{
      if(!/^RD1 [0-3] [0-9a-f ]+$/.test(s)||s.length>60000){res.writeHead(400).end();return;}
      windows.push(s);res.end();
      if(windows.length===32){
        const ok=[0,1,2,3].every(k=>windows.filter(w=>w[4]===String(k)).length===8);
        if(ok)fs.writeFileSync(path.join(assets,'../replay.txt'),windows.join('\n')+'\n',{flag:'wx'});
        console.log('capture groups',ok?'4 x 8':'incomplete');
        finish(ok);
      }
    });return;
  }
  if(p==='/'+key+'/report' && req.method==='POST'){
    let s='';req.on('data',chunk=>{if(s.length<1024)s+=chunk});
    req.on('end',()=>{ console.log(s.slice(0,350)); res.end(); if(/^PASS|^FAIL/.test(s))finish(s.startsWith('PASS')); });return;
  }
  if(p==='/'+key) {
    if(req.method!=='GET'||req.headers['sec-fetch-dest']!=='document'){res.writeHead(403).end();return;}
    const html=fs.readFileSync(path.join(assets,'index.html'),'utf8');
    res.writeHead(200,{'Content-Type':'text/html; charset=utf-8','Cache-Control':'no-store','Referrer-Policy':'no-referrer'});
    pipeline(Readable.from(testDocument(html,url.searchParams.has('reuse'))),res).catch(err=>{
      if(!done){console.error(err.message);finish(false);}
    });
    return;
  }
  if(!/^\/[\w-]+\.(js|wasm)$/.test(p) || !fs.existsSync(assets+p)){res.writeHead(404).end();return;}
  res.writeHead(200,{'Content-Type':p.endsWith('wasm')?'application/wasm':'text/javascript'});
  if(capture&&p==='/worker.js')res.write(`
    let replayBlobs;
    const originalFetch=self.fetch.bind(self);
    self.addEventListener('message',e=>{if(e.data.type==='start')replayBlobs=e.data.replayBlobs;});
    const reply=key=>{const data=replayBlobs.get(String(key));return {ok:true,arrayBuffer:async()=>data.buffer,json:async()=>JSON.parse(new TextDecoder().decode(data))}};
    self.fetch=(key,...args)=>replayBlobs?.has(String(key))?Promise.resolve(reply(key)):originalFetch(key,...args);
    self.caches.open=async()=>({match:async key=>replayBlobs?.has(String(key))?reply(key):undefined});
  `);
  fs.createReadStream(assets+p).pipe(res);
});
server.listen(0,'127.0.0.1',()=>{
  const url='http://127.0.0.1:'+server.address().port+'/'+key+'?locked&nointro&touchhud&stats'+(process.argv.includes('--match')?'&matchTest':'');
  child=spawn(browser,['--headless=new','--disable-extensions','--mute-audio','--no-first-run','--disable-background-networking','--no-default-browser-check','--user-data-dir='+profile,'--autoplay-policy=no-user-gesture-required',url],{windowsHide:true,stdio:'ignore'});
  child.on('error',err=>{console.error(err.message);finish(false)});
  child.on('exit',code=>{if(!done){console.error('Browser exited',code);finish(false)}});
  timer=setTimeout(()=>{console.error('Timed out before test completion');finish(false)},process.argv.includes('--match')?145000:90000);
});
