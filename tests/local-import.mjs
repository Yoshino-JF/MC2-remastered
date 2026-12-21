import {openAsBlob, readFileSync, existsSync, writeFileSync} from 'node:fs';
import assert from 'node:assert/strict';
import path from 'node:path';
import {pathToFileURL} from 'node:url';
const root=path.resolve(process.argv[2],'assets');
const {importGame}=await import(pathToFileURL(path.join(root,'local-game.js')).href);
const [apk,zip]=await Promise.all(['apk','zip'].map(ext=>openAsBlob('input/mc2-105.'+ext)));
// Exercise the signed build's importer with disk-backed Blobs, no browser, HTTP server or downloads.
const stored=new Map();
const files=new Map();
let manifest,finished=false;
globalThis.fetch=()=>{throw Error('Unexpected network access in the offline test')};
globalThis.caches={open:async()=>({
  delete:async key=>stored.delete(key),
  match:async key=>files.has(key)?new Response(files.get(key)):undefined,
  async put(key,response){
    const file=await response.blob();
    if(key.endsWith('/manifest.json'))manifest=JSON.parse(await file.text());
    stored.set(key,file.size);
    files.set(key,file);
  }
})};
const base='https://appassets.androidplatform.net/game/';
assert.match(readFileSync(path.join(root,'index.html'),'utf8'),/<html lang="zh-CN">/);
await assert.rejects(importGame(new Blob([new Uint8Array(32)]),zip,base,()=>{}),/无法读取所选的 APK。无法识别压缩包/);
assert.equal(stored.size,0);
await importGame(apk,zip,base,state=>{finished=state.active===false});
assert(finished);
assert.equal(stored.get(base+'libsandstorm2.so'),7931887);
if(existsSync(path.join(root,'cache-lab.js'))){
  const {checkCachedLibrary}=await import(pathToFileURL(path.join(root,'cache-lab.js')).href);
  const chunks=[],opened=[];
  const bridge={part(offset,chunk){chunks.push(offset+' '+chunk);return true;},open(ok){opened.push(ok);}};
  const saved=files.get(base+'libsandstorm2.so');
  let key,cacheName;
  await checkCachedLibrary(bridge,{async match(url,opts){
    key=url;cacheName=opts.cacheName;
    return new Response(saved);
  }},base);
  assert.equal(key,base+'libsandstorm2.so');
  assert.equal(cacheName,'mc2-local-game-v1');
  assert.deepEqual(opened,[true]);
  assert.equal(chunks.length,Math.ceil(7931887/24576));
  writeFileSync(path.join(root,'../cache-transfer.txt'),chunks.join('\n'));
  for(const match of [async()=>undefined,async()=>{throw Error('Cache unavailable')},
                      async()=>new Response('wrong'),async()=>new Response(saved,{status:404})]){
    await checkCachedLibrary(bridge,{match},base);
  }
  await checkCachedLibrary({...bridge,part:()=>false},{match:async()=>new Response(saved)},base);
  assert.deepEqual(opened,[true,false,false,false,false,false]);
  console.log('PASS signed launcher cache read, no network, unavailable and incompatible cache fallback');
  if(existsSync(path.join(root,'native-frame.js'))){
    const {transferPreview}=await import(pathToFileURL(path.join(root,'native-frame.js')).href);
    const pack=readFileSync('out/rd-preview/sample.bin');
    const storage={async match(url,opts){
      assert.equal(opts.cacheName,'mc2-local-game-v1');
      return files.has(url)?new Response(files.get(url)):undefined;
    }};
    let received=0,cancelled=0,shown=0,percent=0;
    const screen={
      part:bridge.part,begin:()=>true,cached:()=>false,
      append(p,b){
        const chunk=Buffer.from(b,'base64');
        assert.equal(p,received);
        assert.ok(chunk.length<=98304 && chunk.length>0);
        assert.deepEqual(chunk,pack.subarray(p,p+chunk.length));
        received+=chunk.length;return true;
      },
      showMenu(...args){assert.deepEqual(args,[]);shown++;return true;},
      cancel(){cancelled++;}
    };
    const opening=/0\.8\.(7-opening|8-player)/.test(readFileSync(path.join(root,'index.html'),'utf8'));
    const movieKey=base+'GloftBPHP/data/intro/logo.mp4';
    let movieOffset=0;
    if(opening){
      const original=Buffer.from(await files.get(movieKey).arrayBuffer());
      assert.equal(original.length,26960292);
      screen.needsMovie=()=>true;
      screen.moviePart=(pos,encoded)=>{
        const chunk=Buffer.from(encoded,'base64');
        assert.equal(pos,movieOffset);
        assert.equal(chunk.length,Math.min(98304,original.length-pos));
        assert.deepEqual(chunk,original.subarray(pos,pos+chunk.length));
        movieOffset+=chunk.length;return true;
      };
    }
    await transferPreview(screen,storage,base,n=>{assert.ok(n>=percent && n<=100);percent=n;});
    if(opening){
      assert.equal(movieOffset,26960292);
      let handoffs=0;
      const warm={...screen,cached:()=>true,showMenu(){handoffs++;return true;}};
      movieOffset=0;
      await transferPreview(warm,storage,base,()=>{});
      assert.equal(movieOffset,26960292);
      screen.needsMovie=()=>false;
      let requests=0;
      const optional=fn=>({match:(url,opts)=>{
        if(url!==movieKey)return storage.match(url,opts);
        requests++;return fn();
      }});
      await transferPreview({...warm,needsMovie:()=>false},optional(()=>undefined),base,()=>{});
      assert.equal(requests,0);
      for(const fail of [()=>undefined,()=>new Response('wrong'),()=>{throw Error('evicted');}]){
        await transferPreview(warm,optional(fail),base,()=>{});
      }
      let rejected=0;
      await transferPreview({...warm,moviePart(){rejected++;return false;}},storage,base,()=>{});
      assert.equal(rejected,1);assert.equal(requests,3);assert.equal(handoffs,6);
      console.log('PASS original opening, cold and warm transfer, reuse, missing, truncated, evicted and refused');
    }
    assert.equal(received,pack.length);assert.equal(percent,100);assert.equal(shown,1);assert.equal(cancelled,0);
    const broken={match:(url,opts)=>url.endsWith('libsandstorm2.so')?storage.match(url,opts):undefined};
    await assert.rejects(transferPreview(screen,broken,base,()=>{}),/缺少/);
    await assert.rejects(transferPreview({...screen,append:()=>false},storage,base,()=>{}),/传输失败/);
    assert.equal(shown,1);assert.equal(cancelled,2);
    if(readFileSync(path.join(root,'index.html'),'utf8').includes('id="rd-menu"')){
      received=0;
      let live=0,archiveReads=0;
      await transferPreview({...screen,showMenu(){live++;return true;}},{
        match(url,opts){
          if(url.endsWith('/3d.pak'))archiveReads++;
          return storage.match(url,opts);
        }
      },base,()=>{});
      assert.equal(archiveReads,1);assert.equal(live,1);assert.equal(shown,1);
      assert.equal(received,pack.length);
      await transferPreview({...screen,cached:()=>true,showMenu(){live++;return true;}},broken,base,()=>{});
      assert.equal(live,2);assert.equal(received,pack.length);
      // Obsolete callers must not be able to restore interpolation or 4K.
      for(const stale of [[2160,false,90,true,true,true],[0,false,120,true],[2,false,30]]){
        const calls=[];
        await transferPreview({...screen,cached:()=>true,showMenu(...args){calls.push(args);return true;}},broken,base,()=>{},...stale);
        assert.deepEqual(calls,[[]]);
      }
      const html=readFileSync(path.join(root,'index.html'),'utf8');
      assert.doesNotMatch(html,/<select|rd-(fps|scale|warm|glyph)|fixed90|parallel90/);
      assert.match(html,/<b>原生<\/b><span>自适应宽屏/);
      assert.doesNotMatch(html,/2560 × 1440|>2K<|>4K</);
      assert.match(html,/60 FPS/);
      console.log('PASS single direct preset, obsolete launch arguments ignored');
      assert.equal(live,2);
      console.log('PASS live menu dispatch and single archive lookup');
    }
    console.log('PASS signed GLES preview cache transfer and abort paths',received);
  }
}
assert.equal(Object.keys(manifest).length,1267);
assert.equal(Object.keys(manifest).filter(k=>k.endsWith('.pak')).length,5);
assert.ok(files.get(base+'GloftBPHP/data/2d/fonts/wqyzenhei.ttf')?.size>0,'Chinese font missing');
const texts=files.get(base+'GloftBPHP/data/texts.pak');
assert.ok(texts && Buffer.from(await texts.arrayBuffer()).includes(Buffer.from('text.CN.lang')),'Chinese text table missing');
for (const [key,size] of Object.entries(manifest))assert.equal(stored.get(new URL(key,base).href),size);
const script=readFileSync('smoke.mjs','utf8');
assert.doesNotMatch(script,/application\/octet-stream|files\.has\(p\)|fetch\(['"]\/KEY\/['"]/);
console.log('PASS offline import via local files: ARM library, 1267 files, 5 PAKs; no browser or downloads');

if(existsSync(path.join(root,'native-launch.js'))){
  for(const retired of ['worker.js','mc2engine.wasm','mc2hot.wasm','main.js','sw.js']){
    assert(!existsSync(path.join(root,retired)),retired);
  }
  console.log('PASS exclusive ARM64 launcher and no WebView game worker');
}else{
const {extraPlan,loadExtras}=await import(pathToFileURL(path.join(root,'preload.js')).href);
const assets=new Map(),url=key=>new URL(key,base).href;
for(const key of Object.keys(manifest).filter(key=>key.endsWith('.pak')))
  assets.set(key,new Uint8Array(await files.get(url(key)).arrayBuffer()));
const plan=extraPlan(manifest,true);
assert.equal(plan.files.length,1262);
assert.equal(plan.bytes,176259372);
assert.deepEqual(extraPlan(manifest,false),{files:[],bytes:0});
assert.throws(()=>extraPlan({'oversize':193*1024*1024},true));
let progress=0;
await loadExtras(plan,assets,url,async()=>{},size=>{assert(size>=progress);progress=size;});
assert.equal(progress,plan.bytes);assert.equal(assets.size,1267);
const worker=readFileSync(path.join(root,'worker.js'),'utf8');
assert.match(worker,/msg\.preload===true && !msg\.practice && !msg\.virtualIP/);
assert.match(worker,/await loadExtras\(plan,residentArchives,[^]*?await loadSaves\(\)/);
const readBody=worker.slice(worker.indexOf('function fileRead('),worker.indexOf('// ---------- saves'));
const dest=new Uint8Array(128*1024);
let xhr=0,chunks=0,total=0;
class UnexpectedXHR { constructor(){xhr++;throw Error('Unexpected synchronous read');} }
const read=new Function('manifest','residentArchives','memView','XMLHttpRequest',readBody+'\nreturn fileRead;')(
  manifest,assets,{u8:()=>dest},UnexpectedXHR);
for(const [key,size] of Object.entries(manifest)) {
  const src=files.get(url(key));
  for(let off=0;off<size;off+=dest.length) {
    const n=read(key,off,0,dest.length);
    assert.equal(n,Math.min(dest.length,size-off));
    const expected=new Uint8Array(await src.slice(off,off+n).arrayBuffer());
    assert.equal(Buffer.compare(dest.subarray(0,n),expected),0,'contents differ at '+off);
    total+=n;chunks++;
  }
  assert.equal(read(key,size,0,1),0);
}
assert.equal(xhr,0);
assert.equal(total,355304500);
const before=assets.size;
for(const invalid of ['missing',plan.files[0][0]]) {
  const scratch=new Map([['primary.pak',new Uint8Array(1)]]);
  await assert.rejects(loadExtras({files:[[invalid,987654321]],bytes:987654321},scratch,url,async()=>{},()=>{}));
  assert.deepEqual([...scratch.keys()],['primary.pak']);
}
assert.equal(assets.size,before);
console.log('PASS full preload: '+total+' bytes, '+chunks+' checked chunks, '+xhr+' sync requests');
}
