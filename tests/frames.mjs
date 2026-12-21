import test from 'node:test';
import assert from 'node:assert/strict';
import {pathToFileURL} from 'node:url';
import {resolve} from 'node:path';
import {readFileSync} from 'node:fs';
const path=name=>resolve(process.argv[2],'assets',name+'.js');
const {FrameClock,FrameProfile,queueEvent,attachDisplayRelay}=await import(pathToFileURL(path('frames')));
const {Trace}=await import(pathToFileURL(path('diagnostics')));
function display(){
  let now=0;const events=[];
  const clock={performance:{now:()=>now},requestAnimationFrame:f=>clock.raf=f,cancelAnimationFrame(){},
    setTimeout:(f,d)=>{clock.delay=d;return clock.timer=f;},clearTimeout(){}};
  const loop=new FrameClock(()=>{events.push('run');loop.schedule();},()=>clock.visible!==false,e=>events.push(e),clock);
  loop.schedule();
  return {clock,events,loop,fire(t,fn=clock.raf){now=t;fn();}};
}
test('high refresh callbacks pace at 60 without catching up after a long frame',()=>{
  for(const hz of [60,90,120,180]){
    const d=display();
    for(let i=0;i<hz;i++)d.fire(i*1000/hz);
    assert.equal(d.events.length,60);
    d.fire(4100);d.fire(4101);assert.equal(d.events.length,61);
  }
});
test('missing vsync keeps the outstanding display request and rejects stale timers',()=>{
  const {clock,events,loop,fire}=display();
  const old=clock.raf,watch=clock.timer;
  loop.schedule();assert.equal(clock.raf,old);assert(clock.delay<=70);
  fire(64,watch);assert(clock.delay<=17);assert.equal(clock.raf,old);
  fire(65,old);fire(66,watch);assert.deepEqual(events,['timer','run']);
  const late=clock.timer;
  fire(81);fire(84,late);
  assert.deepEqual(events,['timer','run','vsync','run']);
  clock.visible=false;fire(720,clock.timer);
  assert.equal(events.length,4);clock.visible=true;fire(751);
  assert.equal(events.length,5);
});
test('a 49ms render does not pay another 18ms and delayed worker vsync can win again',()=>{
  let now=0,frames=0,requests=0;
  const c={performance:{now:()=>now},requestAnimationFrame:f=>{requests++;return c.raf=f;},
    setTimeout:(f,d)=>{c.delay=d;return c.timer=f;},clearTimeout(){},cancelAnimationFrame(){}};
  const changes=[];
  const loop=new FrameClock(()=>{frames++;now+=49;loop.schedule();},()=>true,v=>changes.push(v),c);
  loop.schedule();
  for(let i=0;i<20;i++){now+=c.delay;c.timer();assert(c.delay<=1,'extra wait '+c.delay);}
  assert.equal(requests,1);assert.equal(frames,20);
  const stale=c.timer;c.raf();stale();
  assert.deepEqual(changes,['timer','vsync']);assert.equal(frames,21);
});
test('the page can supply vsync until the worker recovers, with one request at a time',()=>{
  const {loop,events,fire,clock}=display();
  let listener,callback,requests=0;
  const worker={addEventListener:(type,f)=>{listener=f;},postMessage:m=>loop.pulse(m.id)};
  attachDisplayRelay(worker,{requestAnimationFrame:f=>{callback=f;requests++;}});
  loop.askDisplay=id=>listener({data:{type:'clock-request',id}});
  fire(64,clock.timer);assert.equal(requests,1);
  const first=callback;fire(81,first);fire(82,first);
  assert.deepEqual(events,['timer','run','display','run']);assert.equal(requests,2);
  const pending=callback;fire(98,clock.raf);fire(115,pending);
  assert.deepEqual(events,['timer','run','display','run','vsync','run']);
  assert.equal(requests,2);
});
test('display relay pacing stays bounded at 120Hz and survives loss of both clocks',()=>{
  const {loop,events,fire,clock}=display();
  let id;loop.askDisplay=n=>{id=n;};
  fire(64,clock.timer);
  for(let i=1;i<=120;i++)fire(64+i*1000/120,()=>loop.pulse(id));
  assert.equal(events.filter(x=>x==='run').length,61);
  const held=id;
  for(let i=1;i<=10;i++)fire(1064+i*20,clock.timer);
  assert.equal(id,held);assert.equal(events.filter(x=>x==='run').length,71);
  fire(1284,()=>loop.pulse(held));assert.equal(events.at(-2),'display');
});
test('only consecutive same-finger drag samples are combined, never taps, pause, or cancellation',()=>{
  const q=[],touch=(action,x,id=0)=>({kind:'touch',id,action,x,y:x});
  const input=[touch(1,1),touch(2,2),touch(2,3),touch(2,4,1),touch(2,5),
    {kind:'pause'},touch(2,6),touch(2,-1),touch(0,7)];
  for(const ev of input)queueEvent(q,ev,true);
  assert.deepEqual(q,input.filter((_,i)=>i!==1));
  const raw=[];for(const ev of input)queueEvent(raw,ev,false);
  assert.deepEqual(raw,input);
});
test('slow frames and a stuck phase remain visible even after long sessions',()=>{
  let report;
  const trace=new Trace(s=>{report=s;},()=>{});
  trace.begin(0);
  const p=new FrameProfile(m=>trace.event(150001,m));
  p.begin(0,2);p.render(3);p.hud(63);p.finish(70);
  p.begin(77,0);p.render(77);p.hud(82);p.finish(82);
  const stats=p.stats();
  assert.deepEqual(stats,{peakInput:3,peakGame:60,peakHud:7,peakGap:77,merged:0,longFrames:1,
    avgWait:7,glSamples:1,glWall:0,sampleGame:60});
  assert.equal(p.stats().peakGame,0);
  for(let i=1;i<=150;i++)trace.event(i*1000,{type:'stats',icount:7123456789012,inputs:999999,draws:200,...stats});
  p.begin(150001,2);p.render(150002);
  trace.check(157000);
  assert.match(report,/last_stage=render frame=3/);
  assert.match(report,/heartbeat missing 7000ms/);
  assert(report.length<=23000);
});
test('a slow frame records just its own work across memory growth and counter rollover',()=>{
  const p=new FrameProfile(()=>{});
  let allocations=0,calls=0;
  const exp={memory:new WebAssembly.Memory({initial:1}),mc2_alloc(){allocations++;return 16;},mc2_stats(ptr){
    const v=new Uint32Array(this.memory.buffer,ptr,6);
    v.set(calls++===0?[0xfffffffd,4,0,0,0xfffffffe,1]:[9,5,0,0,5,1]);
  }};
  p.begin(0,0);p.render(1,exp);exp.memory.grow(1);p.hud(103,exp,47);p.finish(104);
  p.begin(105,0);p.render(106,exp);p.hud(115,exp,9);p.finish(116);
  const stats=p.stats();assert.deepEqual(stats.peakDetail,{ops:12,draws:47,bytes:7});
  assert.equal(allocations,1);assert.equal(p.stats().peakDetail,undefined);
  let report;const t=new Trace(text=>{report=text;},()=>{});
  t.event(1000,{type:'stats',...stats});
  assert.match(report,/1000ms=102\(ops=12,draws=47,read_bytes=7\)/);
});
test('packaged worker keeps practice and LAN timing separate and preserves touch HUD paths',()=>{
  const worker=readFileSync(path('worker'),'utf8');
  assert.match(worker,/if\(!msg.practice && !msg.virtualIP\) \{\s+profile=new FrameProfile/);
  assert.match(worker,/hudScan\(clock\?40:12\)/);
  assert.match(worker,/scheduleFrame\(\);/);
  assert.match(worker,/if\(msg.smooth\)clock=new FrameClock/);
  assert.match(worker,/case 'clock-pulse': clock\?\.pulse\(m.id\)/);
  assert.match(readFileSync(path('main'),'utf8'),/attachDisplayRelay\(worker\)/);
  assert.match(worker,/queueEvent\(queue/);
  assert.match(readFileSync(path('main'),'utf8'),/smooth:document.getElementById\('mode'\).value==='solo'/);
});
test('translation is opt-in for solo only and the original engine remains available',()=>{
  const worker=readFileSync(path('worker'),'utf8');
  assert.match(worker,/useHot=!!msg.hot && !msg.practice && !msg.virtualIP/);
  assert.match(worker,/useHot \? "mc2hot.wasm" : "mc2engine.wasm"/);
  assert.match(readFileSync(path('main'),'utf8'),/hot:document.getElementById\('mode'\).value==='solo'/);
  const dir=resolve(process.argv[2],'assets');
  assert.match(readFileSync(resolve(dir,'index.html'),'utf8'),/type="checkbox" id="hot">/);
  for(const name of ['mc2hot','mc2engine']){
    const wasm=readFileSync(resolve(dir,name+'.wasm'));
    if(name==='mc2hot')assert.doesNotMatch(wasm.toString('latin1'),/DeepSeek|[\\/]build-[0-9a-f]{32}[\\/]/i);
    const m=new WebAssembly.Module(wasm);
    assert.equal(WebAssembly.Module.imports(m).some(i=>i.name==='js_run'),name==='mc2hot');
    assert(!WebAssembly.Module.exports(m).some(i=>i.name==='validate_hot'));
  }
});
test('a rejected compiler falls back without a retry storm',async()=>{
  const {hotHost}=await import(pathToFileURL(path('hot')));
  const memory=new WebAssembly.Memory({initial:1});
  const host=hotHost(()=>memory);
  for(let i=0;i<20;i++)assert.equal(host.js_compile(0,8),0);
  assert.equal(host.stats().hotRejected,3);
  assert.equal(host.stats().hotBlocks,0);
  assert.equal(host.js_run(0,0,0,0,32),0);
  assert.equal(host.stats().hotOps,0);
  assert.equal(host.stats().hotFallbacks,1);
});
