import assert from 'node:assert/strict';
import {test} from 'node:test';
import fs from 'node:fs';
import path from 'node:path';
import {pathToFileURL} from 'node:url';
const base = path.resolve(process.argv[2],'assets');
test('1.0.5 chooses Chinese for players and English for the automated seat',()=>{
  const worker=fs.readFileSync(path.join(base,'worker.js'),'utf8');
  const bridge=worker.slice(worker.indexOf('function javaCall(req) {'),worker.indexOf('const imports = {'));
  const language=new Function('self',bridge+'\nreturn javaCall({m:"GetPhoneLanguage",a:[]});');
  assert.equal(language({}),'i:7');
  assert.equal(language({botSeat:true}),'i:0');
});
const load = file => import(pathToFileURL(path.join(base,file)).href);
const {Room}=await load('room.js'),{Network}=await load('network.js'),{PracticeBot}=await load('bot.js');
function join(board,id){
  const memory={buffer:new ArrayBuffer(65536)}, buf=new Uint8Array(memory.buffer);
  const n=new Network(()=>memory);
  board.join(id,m=>{if(m.op==='hello'){n.ip=m.ip;n.online=true;}else n.receive(m);});
  n.emit=m=>{board.route(id,m);return true};
  const addr=(ip,port)=>{buf.set([2,0,port>>8,port&255,...ip.split('.').map(Number)],64);return 64};
  const call=(op,...args)=>n.call(op,[...args,0,0,0,0,0,0]);
  return {n,call,addr,buf};
}
test('LAN discovery stays in one room, supports join and disconnect',()=>{
  const board=new Room(), a=join(board,'host'),b=join(board,'bot'),other=join(new Room(),'other');
  for(const p of [a,b,other]){
    assert.equal(p.call(0,2,2),512);
    assert.equal(p.call(1,512,p.addr('0.0.0.0',23000),16),0);
  }
  a.buf.set([8,3,1],128);
  assert.equal(a.call(6,512,128,3,0,a.addr('255.255.255.255',23000),16),3);
  assert.equal(b.call(7,512,128,3),3);
  assert.deepEqual([...b.buf.slice(128,131)],[8,3,1]);
  assert.equal(other.call(7,512,128,3),-11);
  assert.equal(a.call(7,512,128,3),-11);
  const listener=a.call(0,2,1), client=b.call(0,2,1);
  assert.equal(a.call(1,listener,a.addr('0.0.0.0',24000),16),0);
  assert.equal(a.call(3,listener,4),0);
  assert.equal(b.call(2,client,b.addr(a.n.ip,24000),16),-115);
  const fd=a.call(4,listener,0,0);
  assert(fd>=512 && b.n.sockets.get(client).connected);
  assert.equal(a.call(5,fd,128,3),3);
  assert.equal(b.call(7,client,200,3),3);
  assert.deepEqual([...b.buf.slice(200,203)],[8,3,1]);
  board.leave('host');
  assert.equal(b.call(7,client,128,4),0);
});
test('Practice controller moves, turns, fires, releases contacts and never drives a menu',()=>{
  const touches=[],bot=new PracticeBot(e=>touches.push(e),()=>0.8);
  const layout=[{name:'Thumbstick_camera',cx:460,cy:250},{name:'Fire',cx:670,cy:340},
    {name:'Thumbstick_move',x0:0,y0:260,x1:200,y1:460}];
  bot.layout(layout);
  assert(!bot.step(false,{},0));assert(!bot.step(true,{paused:true},0));assert.equal(touches.length,0);
  for(let i=0;i<35;i++)assert(bot.step(true,{},18));
  assert(touches.some(v=>v.id===0&&v.action===2&&v.y<360));
  assert(!touches.some(v=>v.id===1&&v.action===1&&v.x===670));
  assert(touches.some(v=>v.id===1&&v.action===2&&v.x>460));
  for(let i=0;i<3;i++)bot.step(true,{},8,{x:0});
  assert(touches.some(v=>v.id===1&&v.action===1&&v.x===670));
  for(let i=0;i<7;i++)bot.step(true,{},12);
  assert.equal(bot.state,'patrol');
  for(let i=0;i<4;i++)bot.step(true,{},0);
  assert(touches.some(v=>v.id===0&&v.action===2&&v.x!==100&&v.y>360));
  bot.layout([]);assert(!bot.step(true,{},3));assert.equal(bot.contacts.size,0);
  assert(touches.every(t=>Number.isFinite(t.x)&&Number.isFinite(t.y)));
});
test('No default multiplayer max-rank, campaign unlock, public socket or shared guest profile',()=>{
  const source=file=>fs.readFileSync(path.join(base,file),'utf8');
  assert.doesNotMatch(source('worker.js'),/mc2_unlock|max-wifi-rank|SetXPWifi/);
  assert.doesNotMatch(source('network.js')+source('main.js')+source('session.js'),/new WebSocket|workers\.dev|MC2_RELAY_URL/);
  assert.match(source('saves.js'),/botSeat \? 'mc2-practice-seat-v1' : 'mc2-saves'/);
  assert.match(source('worker.js'),/await loadSaves/);
});

test('signed practice menu routes live difficulty only to the local guest',async()=>{
  const html=fs.readFileSync(path.join(base,'index.html'),'utf8');
  const dropdown=html.match(/<select hidden id="difficulty"[^>]*>([^]*?)<\/select>/)?.[1];
  assert(dropdown);
  assert.deepEqual([...dropdown.matchAll(/value="(\w+)"/g)].map(m=>m[1]),['easy','normal','hard']);
  assert.match(dropdown,/value="normal" selected/);
  assert.match(fs.readFileSync(path.join(base,'worker.js'),'utf8'),/pilot\?\.toggle\(m.enabled,m.difficulty\)/);
  const {setupSession}=await load('session.js');
  const nodes={},workers=[],timers=globalThis.setInterval;
  const node=()=>({style:{},dataset:{},append(){},addEventListener(){},getContext(){return {};},
    transferControlToOffscreen(){return {};}});
  const el=id=>nodes[id]??=node();
  globalThis.document={body:node(),getElementById:el,createElement:node,addEventListener(){}};
  globalThis.Worker=class {
    constructor(){workers.push(this);}
    messages=[];
    postMessage(m){this.messages.push(m);}
    addEventListener(){}
  };
  globalThis.setInterval=()=>0; // no canvas polling, test only session and seat transitions
  try {
    const player=new Worker();
    el('mode').value='practice';el('difficulty').value='normal';
    const session=setupSession(player);
    await session.prepare();session.started('local/');
    const guest=workers[1];assert.equal(workers.length,2);
    guest.onmessage({data:{type:'ready'}});
    const last=()=>guest.messages.at(-1);
    assert.deepEqual(last(),{type:'pilot',enabled:true,difficulty:'normal'});
    assert.equal(el('difficulty').hidden,false);
    el('difficulty').value='hard';el('difficulty').onchange();
    assert.deepEqual(last(),{type:'pilot',enabled:true,difficulty:'hard'});
    el('swap').onclick();assert(el('difficulty').hidden);assert(!last().enabled);
    const n=guest.messages.length;el('difficulty').onchange();
    assert.equal(guest.messages.length,n);
    el('swap').onclick();assert.deepEqual(last(),{type:'pilot',enabled:true,difficulty:'hard'});
    assert(!player.messages.some(m=>m.type==='pilot'));
  } finally {
    globalThis.setInterval=timers;delete globalThis.document;delete globalThis.Worker;
  }
});
test('player and guest resolve separate save stores on reopen, before the engine loads',async()=>{
  const {openSaveDatabase}=await load('saves.js');
  const worker=fs.readFileSync(path.join(base,'worker.js'),'utf8');
  assert.match(worker,/if\(msg.practice\) self.botSeat=true;[^]*?await loadSaves\(\)/);
  const stores=new Map();
  globalThis.self={};
  globalThis.indexedDB={open(name,version){
    assert.equal(version,1);
    if(!stores.has(name))stores.set(name,new Map());
    const req={result:stores.get(name)};
    Promise.resolve().then(()=>req.onsuccess());
    return req;
  }};
  try {
    for(const guest of [false,true,false,true]){
      self.botSeat=guest;
      const db=await openSaveDatabase();
      const marker=guest?'guest-test':'player-test';
      if(db.has('fixture'))assert.equal(db.get('fixture'),marker);
      else db.set('fixture',marker);
    }
    assert.equal(stores.size,2);
    assert.equal(stores.get('mc2-saves').get('fixture'),'player-test');
  } finally {delete globalThis.indexedDB;delete globalThis.self;}
});
