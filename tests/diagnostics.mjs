import {test} from 'node:test';
import assert from 'node:assert/strict';
import {readFileSync} from 'node:fs';
import {resolve} from 'node:path';
import {pathToFileURL} from 'node:url';
const asset=name=>resolve(process.argv[2],'assets',name);
const {Trace}=await import(pathToFileURL(asset('diagnostics.js')).href);
function create(){
  const writes=[],alerts=[];
  const t=new Trace(text=>writes.push(text),show=>alerts.push(show));
  return {t,writes,alerts};
}
test('diagnostic output separates translated instruction count, fallback and disabled mode',()=>{
  const {t,writes}=create();
  t.begin(0);t.event(1,{type:'stats'});
  assert.match(writes.at(-1),/jit=off/);
  t.event(2,{type:'stats',hotBlocks:32,hotOps:4294967300,hotFallbacks:1,hotRejected:2,hotMs:7});
  assert.match(writes.at(-1),/jit=32 jit_ops=4294967300 jit_back=1 jit_reject=2 jit_ms=7/);
});
test('relay jitter is counted without a storage write on every clock switch',()=>{
  const {t,writes}=create();t.begin(0);
  for(let i=0;i<60;i++){
    t.event(i,{type:'pacing',source:i%2?'display':'timer'});
    t.event(i,{type:'phase',stage:'waiting',index:i});
  }
  assert.equal(writes.length,1);
  t.event(1000,{type:'stats',avgWait:1.3,glSamples:5,glWall:3.7,sampleGame:16.8});
  assert.match(writes.at(-1),/clock=display vsync_n=0 display_n=30 timer_n=30/);
  assert.match(writes.at(-1),/wait_ms=1 gl_ms=4 sample_ms=17 gl_n=5/);
  t.event(2000,{type:'stats'});
  assert.match(writes.at(-1),/vsync_n=0 display_n=0 timer_n=0 jit=off$/);
});
test('stalled player prompts once, then clears on recovery; background time excluded',()=>{
  const {t,writes,alerts}=create();
  t.check(9000);assert.equal(writes.length,0);
  t.begin(10000);t.event(11000,{type:'stats',fps:39.2,inputs:21,draws:120});
  t.visibility(11500,false);t.check(90000);t.visibility(100000,true);
  t.check(105999);assert.equal(alerts.length,0);
  t.check(106000);t.check(110000);assert.deepEqual(alerts,[true]);
  t.event(110500,{type:'stats',fps:5});
  assert.deepEqual(alerts,[true,false]);
  assert.match(writes.at(-1),/fps=39 .*draws=120 .*inputs=21/);
  assert.match(writes.at(-1),/heartbeat missing 6000ms no pending sync read\n110500ms heartbeat recovered/);
});
test('only the latest 100 sanitized lines are retained; raw payloads never enter a report',()=>{
  const {t,writes,alerts}=create();
  for(let i=0;i<140;i++)t.event(i,{type:'stats',heap:1024});
  t.event(141,{type:'wire',packet:'SECRET'});
  t.event(142,{type:'log',text:'SECRET'});
  t.event(143,{type:'storage',seq:2,bytes:60,phase:'begin',data:'SECRET'});
  t.event(144,{type:'storage',seq:2,bytes:60,phase:'abort',reason:'QuotaExceededError SECRET'});
  t.event(145,{type:'context-lost'});
  t.event(146,{type:'fatal',text:'RuntimeError SECRET wasm-function[123]'});
  const report=writes.at(-1);
  assert.equal(report.split('\n').length,100);assert(!report.includes('SECRET'));
  assert.match(report,/save #2 begin bytes=60\n144ms save #2 abort bytes=60 QuotaExceededError/);
  assert.match(report,/context-lost\n146ms fatal RuntimeError wasm-function\[123\]/);
  assert(alerts.at(-1));
});
test('early campaign stalls survive log rollover, without growing the Android report',()=>{
  const {t,writes}=create();
  for(let i=0;i<12;i++)t.event(i*1000,{type:'stats',peakGame:1800-i*100});
  for(let i=0;i<180;i++)t.event(20000+i*1000,{type:'stats',peakGame:14,hotBlocks:1024,hotReuse:50,hotCapped:1});
  const report=writes.at(-1);
  assert.match(report,/^longest_game_ms 0ms=1800 .*7000ms=1100\n/);
  assert.match(report,/jit_reuse=50 jit_cap=1$/);
  assert(report.length<=23000 && report.split('\n').length<=100);
});
test('signed worker reports real transaction lifecycle callbacks without changing save content',()=>{
  const worker=readFileSync(asset('worker.js'),'utf8');
  const src=worker.slice(worker.indexOf('let saveSequence='),worker.indexOf('// ---------- Java static methods'));
  assert(src.includes('function persist('));
  const messages=[],writes=[],events={};
  const transaction={objectStore:()=>({put:(data,path)=>writes.push({data,path})}),
    addEventListener:(key,fn)=>{events[key]=fn;}};
  const db={transaction:()=>transaction};
  const persist=new Function('db','self','postMessage',src+'\nreturn persist;')(db,{},m=>messages.push(m));
  const fixture=new Uint8Array([4,5,6]);persist('private.dat',fixture);
  assert.deepEqual(writes,[{data:fixture,path:'private.dat'}]);
  assert.deepEqual(messages.map(m=>m.phase),['begin']);
  transaction.oncomplete();persist('private.dat',fixture);
  transaction.error={name:'AbortError'};transaction.onabort();events.abort();
  assert.deepEqual(messages.filter(m=>m.type==='storage').map(m=>[m.seq,m.phase]),
    [[1,'begin'],[1,'commit'],[2,'begin'],[2,'abort']]);
  assert.equal(messages.at(-1).type,'save-error');
  assert(!JSON.stringify(messages).includes('private.dat'));
});
test('startup offers last report before any game starts and diagnostic sink failures are isolated',()=>{
  for(const [file,pattern] of [['index.html',/id="last-report"/],['main.js',/diagnostics.begin\(\)/],
    ['worker.js',/inputs:inputCount/],['worker.js',/webglcontext/]]){
    assert.match(readFileSync(asset(file),'utf8'),pattern);
  }
  const trace=new Trace(()=>{throw Error('storage unavailable');},()=>{});
  assert.doesNotThrow(()=>{trace.begin(0);trace.check(6500);});
});
test('diagnostic distinguishes a blocked synchronous read from a stall after completion',()=>{
  const {t,writes}=create();t.begin(0);
  t.event(10,{type:'residency',count:5,bytes:0});
  t.event(200,{type:'read-start',bytes:131072,total:819200,path:'PRIVATE'});
  t.check(6200);
  assert.match(writes.at(-1),/read pending_ms=6000 request=131072 file_size=819200/);
  t.event(6400,{type:'read-end',elapsed:6200,status:200});
  t.event(6500,{type:'stats',fps:3});t.check(12500);
  assert.match(writes.at(-1),/resident=5 sync_reads=1 peak_read_ms=6200/);
  assert.match(writes.at(-1),/no pending sync read$/);
  assert(!writes.at(-1).includes('PRIVATE'));
});
