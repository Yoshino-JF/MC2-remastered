import assert from 'node:assert/strict';
import {openAsBlob,readFileSync} from 'node:fs';
import path from 'node:path';
import {pathToFileURL} from 'node:url';
const dir=path.resolve(process.argv[2],'assets');
const html=readFileSync(path.join(dir,'index.html'),'utf8');
assert.match(html,/0\.8\.8-player/);
assert.doesNotMatch(html,/rd-hud|rd-saves|rd-textures|rd-menu|启动器|设置|材质包|日志|<select/);
const js=pathToFileURL(path.join(dir,'native-launch.js')).href;
const base='https://appassets.androidplatform.net/';
const lib=base+'game/libsandstorm2.so';
const ids=Array.from(html.matchAll(/ id="([^"]+)"/g),m=>m[1]);
const timers=[];
const realTimeout=globalThis.setTimeout;
globalThis.setTimeout=(fn,ms,...args)=>ms===2500?timers.push(fn):realTimeout(fn,ms,...args);
for(const mode of ['fresh','cached','restore','hidden','refused','broken','unavailable']){
  const el=Object.fromEntries(ids.map(k=>[k,{files:[],hidden:k==='panel'||k==='choose'}]));
  let stored=mode!=='fresh',starts=0,imports=0;
  globalThis.location={href:base+'index.html'+(mode==='restore'?'?restore':'')};
  globalThis.document={hidden:mode==='hidden',getElementById:id=>el[id]};
  globalThis.window={RetroPreview:{
    part:()=>true,begin:()=>true,cached:()=>true,needsMovie:()=>false,
    showMenu(){assert(el.panel.hidden);starts++;return mode!=='refused';},cancel(){}
  }};
  globalThis.caches={
    async match(url){
      if(mode==='unavailable')throw Error('storage offline');
      assert.equal(url,lib);
      return stored?new Response(new Uint8Array(mode==='broken'?11:7931887)):undefined;
    },
    async open(){return {async delete(){},async put(key,r){
      if(key===lib)stored=true;
      if(key.endsWith('manifest.json'))imports++;
      await r.body?.cancel();
    }};}
  };
  await import(js+'?test='+mode);
  for(let i=0;i<100 && el.panel.hidden&&!starts;i++)await new Promise(r=>realTimeout(r,10));
  if(mode==='fresh'){
    assert(!el.files.hidden && !el.panel.hidden && starts===0);
    await el.load.onclick();assert.equal(starts,0);
    el.apk.files=[await openAsBlob('input/mc2-105.apk')];
    el['data-zip'].files=[await openAsBlob('input/mc2-105.zip')];
    await Promise.all([el.load.onclick(),el.load.onclick()]);
    assert(stored && imports===1);
  }
  if(['fresh','cached'].includes(mode)){
    assert.equal(starts,1);assert(el.panel.hidden);
    assert.equal(timers.length,1);timers.pop()();
    assert(!el.panel.hidden && el.files.hidden);
  }else{
    assert(!el.panel.hidden);
    assert.equal(starts,mode==='refused'?1:0);
    assert.equal(el.files.hidden,mode!=='unavailable');
    assert.equal(timers.length,0);
  }
  console.log('PASS player entry',mode,starts);
}
globalThis.setTimeout=realTimeout;
