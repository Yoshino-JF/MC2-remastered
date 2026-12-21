import assert from 'node:assert/strict';
import {readFileSync,readdirSync} from 'node:fs';
import path from 'node:path';
import {pathToFileURL} from 'node:url';

const dir=path.resolve(process.argv[2],'assets');
const dex=readFileSync(path.join(dir,'..','classes.dex'));
assert(!dex.includes(Buffer.from('上次运行中断，返回后可重试。')), 'stale session still blocks a fresh launch');
for(const key of ['windowPhase','windowPid','windowStart','getHistoricalProcessExitReasons'])
  assert(dex.includes(Buffer.from(key)), 'missing window diagnostics: '+key);
const html=readFileSync(path.join(dir,'index.html'),'utf8');
const player=html.includes('0.8.8-player');
const opening=html.includes('0.8.7-opening') || player;
const studio=opening || html.includes('0.8.6-janfors');
if(opening){
  for(const key of ['needsMovie','moviePart','rd-mc2-opening-105.mp4',' movie='])assert(dex.includes(Buffer.from(key)),key);
  assert.match(readFileSync(path.join(dir,'native-frame.js'),'utf8'),/GloftBPHP\/data\/intro\/logo\.mp4/);
}
const expectedAssets=['cache-lab.js','index.html','local-game.js','native-frame.js','native-launch.js','ranges.js'];
if(studio){
  expectedAssets.push('janfors-presents.mp4');
  assert.deepEqual(readFileSync(path.join(dir,'janfors-presents.mp4')),readFileSync(new URL('../../art/concepts/Rei/ident-v3/Janfors/Janfors-presents-dark.mp4',import.meta.url)));
  for(const key of ['janfors-presents.mp4',' intro=','prepareAsync','setOnCompletionListener'])assert(dex.includes(Buffer.from(key)),key);
}
assert.deepEqual(readdirSync(dir).sort(),expectedAssets.sort());
if(player){
  assert.doesNotMatch(readFileSync(path.join(dir,'native-frame.js'),'utf8'),/setupPreview|rd-hud/);
  for(const k of ['controlBounds','weaponGesture','controlSizes','退出游戏'])assert(dex.includes(Buffer.from(k)),k);
  await import('./direct-boot.mjs');
  process.exit(0);
}
assert.doesNotMatch(html,/rd-preview|rd-lab|id="start"|worker\.js|\.wasm/);
assert.equal(html.match(/id="rd-menu"/g)?.length,1);
const base=pathToFileURL(path.join(dir,'native-launch.js')).href;
const ids=[...html.matchAll(/ id="([^"]+)"/g)].map(m=>m[1]);
const economy=studio || html.includes('0.8.5-quality');
if(html.includes('0.8.4-touch') || economy){
  assert.doesNotMatch(html,/rd-touch|touch-row|<option/);
  assert.match(html,/自定义，点按键后拖动缩放条/);
  for(const key of ['controlBounds','controlSizes','saveButtonSizes','weaponGesture'])assert(dex.includes(Buffer.from(key)));
  assert(!dex.includes(Buffer.from('setTouchLayout')));
}
const editor=html.includes('0.8.2-touch') || html.includes('0.8.3-touch');
const touchBuild=editor || html.includes('0.8.1-touch');
if(touchBuild){
  assert.deepEqual([...html.matchAll(/<option value="(\d)"/g)].map(m=>Number(m[1])),editor?[5,0,1,2,3,4]:[0,1,2,3,4]);
  if(editor)for(const key of ['buttonSizes','saveButtonSizes'])assert(dex.includes(Buffer.from(key)));
  for(const key of ['touchLayout','setTouchLayout','weaponGesture'])assert(dex.includes(Buffer.from(key)));
  for(const key of ['TrialOil','oilSeed','RDWindow','clearTrial','rd-window-'])assert(!dex.includes(Buffer.from(key)));
}
assert.equal(new Set(ids).size,ids.length);
for(const installed of [false,true]){
  const el=Object.fromEntries(ids.map(id=>[id,{disabled:false,files:[],append(){},showModal(){this.open=true},close(){this.open=false}}]));
  el.files.querySelectorAll=()=>[el.apk,el['data-zip'],el.load,el.cancel];
  const hooks={},calls=[],settings=new Map([['rd-fps','parallel90'],['rd-render-scale','2160']]);
  const on=(k,f)=>hooks[k]=f;
  let hud=true,allow=true;
  const bridge={hud:()=>hud,setHud:v=>hud=v,textureStatus:()=>'2×',textureMenu:()=>calls.push('textures'),
    copyLast:()=>calls.push('copy'),saves:()=>calls.push('saves'),part:()=>true,begin:()=>true,cached:()=>true,
    showMenu:(...args)=>{calls.push(args);return allow},cancel:()=>calls.push('cancel')};
  let layout=touchBuild?0:-1;
  bridge.touchLayout=()=>layout;
  bridge.setTouchLayout=value=>{assert(touchBuild);layout=value;};
  globalThis.location={href:'https://appassets.androidplatform.net/index.html'};
  globalThis.document={getElementById:id=>el[id],addEventListener:on,createElementNS:()=>({setAttribute(){}}),
    querySelectorAll:()=>[el['rd-menu'],el.copy,el.resources,el['rd-hud'],el['rd-touch']].filter(Boolean)};
  globalThis.window={RetroPreview:bridge,addEventListener:on};
  globalThis.localStorage={getItem:k=>settings.get(k)??null,setItem:(k,v)=>settings.set(k,v)};
  globalThis.caches={async match(url,opts){
    assert.equal(url,'https://appassets.androidplatform.net/game/libsandstorm2.so');
    assert.equal(opts.cacheName,'mc2-local-game-v1');
    return installed?new Response(new Uint8Array(7931887)):undefined;
  }};
  await import(base+'?ready='+installed);
  await new Promise(resolve=>setImmediate(resolve));
  const start=el['rd-menu'];
  if(el['touch-row'])assert.equal(el['touch-row'].hidden,!touchBuild);
  if(touchBuild){
    assert.equal(el['rd-touch'].value,'0');
    for(const value of (editor?[5,2,3,4,1,0,3]:[2,3,4,1,0,3])){
      el['rd-touch'].value=String(value);el['rd-touch'].onchange();
      assert.equal(layout,value);
      el['rd-touch'].value='';hooks.focus();
      assert.equal(el['rd-touch'].value,String(value));
      if(value===5)assert.match(el['rd-tip'].textContent,/双指缩放/);
      else assert.equal(el['rd-tip'].textContent.includes('横划'),value>=2);
    }
  }
  assert.equal(start.disabled,false);
  if(!installed){
    await start.onclick();assert(el.files.open);
    await el.load.onclick();assert.match(el['import-note'].textContent,/APK/);
    el.cancel.onclick();assert(!el.files.open);assert.equal(calls.length,0);
    continue;
  }
  assert.equal(start.textContent,'启动游戏');
  assert.equal(settings.get('rd-fps'),'parallel90');
  assert.equal(settings.get('rd-render-scale'),'2160');
  assert(!el['rd-fps'] && !el['rd-scale'] && !el['rd-warm']);
  assert(el['rd-hud'].checked);
  el['rd-hud'].checked=false;el['rd-hud'].onchange();assert(!hud);
  hud=true;hooks.focus();assert(el['rd-hud'].checked);
  el['rd-textures'].onclick();el['rd-saves'].onclick();el.copy.onclick();
  assert.deepEqual(calls,['textures','saves','copy']);
  const first=start.onclick();assert(start.disabled);
  if(touchBuild)assert(el['rd-touch'].disabled);
  await start.onclick();await first;
  if(touchBuild)assert(!el['rd-touch'].disabled && layout===3);
  assert(!start.disabled);assert.equal(calls.length,4);assert.deepEqual(calls.at(-1),[]);
  assert(!dex.includes(Buffer.from('submitView')) && !dex.includes(Buffer.from('fixed90')));
  const lib=readFileSync(path.join(dir,'..','lib','arm64-v8a','libretro_preview.so'));
  if(economy){
    for(const marker of ['rd-economy-v1','economy active=1','manualPack','maxUploadUs='])assert(lib.includes(Buffer.from(marker)),marker);
    assert(dex.includes(Buffer.from('自动增强')));
    assert(!lib.includes(Buffer.from('RD_ECON_HUD')));
  }
  for(const marker of ['submitView','walkShake=','poseGuard=','RD_WALK_TEST'])
    assert(!lib.includes(Buffer.from(marker)), 'unexpected interpolation path '+marker);
  allow=false;await start.onclick();assert(!start.disabled);assert.equal(calls.at(-1),'cancel');
  assert.match(el['rd-message'].textContent,/启动失败/);
  allow=true;
  for(let attempt=0;attempt<3;attempt++){
    const before=calls.length;
    await start.onclick();
    assert.equal(calls.length,before+1);
    assert.deepEqual(calls.at(-1),[]);
    assert(!start.disabled);
  }
}
console.log('PASS sole native entry, existing/missing cache, HUD sync, saves, texture menu, copy, repeated tap and failed launch recovery');
