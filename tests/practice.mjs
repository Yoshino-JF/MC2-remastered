import test from 'node:test';
import assert from 'node:assert/strict';
import {pathToFileURL} from 'node:url';
import {resolve} from 'node:path';
const base=process.argv[2]?resolve(process.argv[2],'assets'):resolve('app/web');
const load=name=>import(pathToFileURL(resolve(base,name+'.js')).href);
const {PracticeBot}=await load('bot');
const layout=[{name:'Thumbstick_camera',cx:490,cy:224,x0:260,y0:60,x1:799,y1:459},
  {name:'Fire',cx:706,cy:385,x0:660,y0:340,x1:752,y1:430},
  {name:'Thumbstick_move',x0:0,y0:260,x1:200,y1:460}];
function controller(seed=71,difficulty='normal'){
  const events=[],down=new Set();
  const bot=new PracticeBot(e=>{
    assert.equal(e.type,'touch');
    assert(Number.isInteger(e.x)&&e.x>=0&&e.x<800&&Number.isInteger(e.y)&&e.y>=0&&e.y<480);
    assert.equal(down.has(e.id),e.action!==1,'touch must have one down before move/up');
    if(e.action===0)down.delete(e.id);else down.add(e.id);
    events.push(e);
  },()=>((seed=(Math.imul(seed,1664525)+1013904223)>>>0)/4294967296),difficulty);
  bot.layout(layout);
  return {bot,events,down,run(n,delta=18,cue=null){
    for(let i=0;i<n;i++)assert(bot.step(true,{},delta,cue));
  }};
}
const shots=events=>events.filter(e=>e.id===1&&e.action===1&&e.x===706).length;
const moves=events=>events.filter(e=>e.id===0&&e.action===2);
function summary(events){
  let longest=0,run=0,forward=0;
  for(const e of moves(events)){
    run=e.y>360?run+1:0;longest=Math.max(run,longest);
    if(e.y<360)forward++;
  }
  return {fire:shots(events),reverse:longest,forward};
}
test('60 simulated seconds without a cue never press Fire',()=>{
  const c=controller();c.run(375);const s=summary(c.events);
  console.log('empty',s);assert.equal(s.fire,0);assert(s.forward>=250);
});
test('stalled movement always returns to forward attempts',()=>{
  const c=controller();c.run(375,0);const s=summary(c.events);
  console.log('wall',s);assert(s.reverse>0&&s.reverse<=6);assert(s.forward>100);
  const sides=new Set(moves(c.events).filter(e=>e.y>360).map(e=>Math.sign(e.x-100)));
  assert.equal(sides.size,2);
});
test('one-frame flashes, peripheral markers and motion alone never activate Fire',()=>{
  const c=controller();c.run(1,9,{x:0});c.run(10);
  c.run(12,9,{x:-0.82});c.run(10,9,{motion:0.5});
  assert.equal(shots(c.events),0);
  assert(c.events.some(e=>e.id===1&&e.action===2&&e.x<490));
});
test('confirmed cue has a reaction delay, releases on loss, and a static cue is limited',()=>{
  const c=controller();c.run(1,8,{x:0.04});assert.equal(shots(c.events),0);
  c.run(2,8,{x:0.04});assert.equal(shots(c.events),1);
  c.run(1);assert(!c.down.has(1));
  c.run(375,8,{x:0});assert(shots(c.events)<=4);
  console.log('held cue',summary(c.events));
});
test('same seed replays exactly, changed conditions break the old recovery loop',()=>{
  for(let i=1;i<=20;i++){
    const a=controller(i),b=controller(i);
    for(const c of [a,b]){c.run(13,0);c.run(45,20);c.run(3,15,{x:0.02});c.run(9,4);}
    assert.deepEqual(a.events,b.events);
    assert(moves(a.events).slice(16,48).filter(e=>e.y<360).length>=21);
  }
});
test('all menu states and manual takeover lift both fingers and forget the cue',()=>{
  for(const state of [{paused:true},{cutscene:true},{loadout:true},{qte:true},null]){
    const c=controller();c.run(3,12,{x:0});assert(c.down.has(1));
    assert(!c.bot.step(!!state,state,0,{x:0}));assert.equal(c.down.size,0);
    const n=c.events.length;c.run(1,12,{x:0});assert.equal(shots(c.events.slice(n)),0);
    c.bot.layout([]);assert(!c.bot.step(true,{},0));assert.equal(c.down.size,0);
  }
});

const {FrameSense,newPilot}=await load('pilot');
function screen(){
  return {
    drawingBufferWidth:800,drawingBufferHeight:480,RGBA:6408,UNSIGNED_BYTE:5121,
    color:48,boxes:[],reads:0,lost:false,isContextLost(){return this.lost;},
    readPixels(left,top,w,h,format,type,bytes){
      this.reads++;
      assert.equal(left*2+w,800);assert.equal(top*2+h,480);
      assert.equal(bytes.length,w*h*4);
      assert.equal(format,this.RGBA);assert.equal(type,this.UNSIGNED_BYTE);
      bytes.fill(this.color);
      for(const [x,y,width,height,r=220,g=20,b=10] of this.boxes){
        for(let j=y;j<y+height;j++)for(let i=x;i<x+width;i++){
          const k=((j-top)*w+i-left)*4;
          bytes[k]=r;bytes[k+1]=g;bytes[k+2]=b;
        }
      }
    }
  };
}
const center=[394,236,12,8];
test('synthetic guest HUD rejects speckles and scenery, and reports signed cue position',()=>{
  const gl=screen(),sense=new FrameSense();
  assert.deepEqual(sense.sample(gl),{delta:null,cue:null});
  gl.boxes=[[394,236,1,1],[398,236,1,1]];
  assert.equal(sense.sample(gl).cue,null);
  gl.boxes=[[300,214,200,44]];assert.equal(sense.sample(gl).cue,null);
  gl.boxes=[[294,212,12,56]];assert.equal(sense.sample(gl).cue,null);
  for(const x of [312,394,470]){
    gl.boxes=[[x,236,12,8]];
    assert(Math.abs(sense.sample(gl).cue.x-(x+6-400)/128)<0.03);
  }
  gl.boxes=[center,[312,236,12,8]];assert.equal(sense.sample(gl).cue.x,0);
});
test('global scene change and a small moving patch give distinct signals',()=>{
  const gl=screen(),sense=new FrameSense();
  sense.sample(gl);gl.color=124;
  const all=sense.sample(gl);assert(all.delta>2);assert.equal(all.cue,null);
  assert.equal(sense.sample(gl).delta,0);
  gl.boxes=[[448,228,32,24,200,200,200]];
  const patch=sense.sample(gl);assert(patch.cue.motion>0.3);assert(patch.delta<2);
  sense.reset();assert.deepEqual(sense.sample(gl),{delta:null,cue:null});
});
test('actual pilot throttles readback, confirms cues, and cancels before its next tick',()=>{
  const stops=[
    p=>p.toggle(false),p=>p.suspend(),p=>p.layout([]),
    p=>p.frame(321,0,false,true),p=>p.frame(321,0,true,false),
    ...[-1,1,2,8,16].map(flag=>p=>p.frame(321,flag,true,true)),
    (p,g)=>{g.lost=true;p.frame(321,0,true,true);}
  ];
  for(const stop of stops) {
    const gl=screen(),events=[],reports=[];
    const p=newPilot(gl,e=>events.push(e),m=>reports.push(m.active));
    gl.boxes=[center];
    p.frame(0,0,true,true);p.toggle(true);p.frame(0,0,true,true);
    p.layout(layout);p.frame(0,0,true,false);assert.equal(gl.reads,0);
    for(const t of [0,1,159,160,319,320])p.frame(t,0,true,true);
    assert.equal(gl.reads,3);assert.equal(shots(events),1);
    stop(p,gl);
    assert.deepEqual(reports,[true,false]);assert.equal(gl.reads,3);
    assert.deepEqual(events.slice(-2).map(e=>[e.id,e.action]),[[0,0],[1,0]]);
    gl.lost=false;p.toggle(true);p.layout(layout);p.frame(322,0,true,true);
    assert.equal(gl.reads,4);assert.equal(shots(events),1);
    gl.boxes=[];p.frame(482,0,true,true);
    assert.equal(shots(events),1);
  }
});
test('the pilot discards pre-stall cues after a long rendering gap',()=>{
  const gl=screen(),events=[],p=newPilot(gl,e=>events.push(e),()=>{});
  gl.boxes=[center];p.toggle(true);p.layout(layout);
  p.frame(0,0,true,true);p.frame(1200,0,true,true);
  assert.equal(shots(events),0);
});

test('joystick output clears a short wall and resumes travel on both sides',()=>{
  // Unit-length steps on a flat toy map. Only the change in position feeds
  // back into the controller, never map coordinates or collision information.
  const exits=new Set();
  for(let seed=1;seed<=20;seed++) {
    const c=controller(seed*137);
    let x=0,y=0,delta=null;
    for(let i=0;i<18 && y<2;i++) {
      c.run(1,delta);
      const m=moves(c.events).at(-1);
      const nextX=x+(m.x-100)/60,nextY=y+(360-m.y)/60;
      if(y<=0 && nextY>0 && Math.abs(nextX)<2.5)delta=0;
      else {x=nextX;y=nextY;delta=12;}
    }
    assert(y>=2,'seed '+seed+' still blocked');
    exits.add(Math.sign(x));
  }
  assert.equal(exits.size,2);
});

test('each difficulty has a bounded reaction delay and forgets a lost cue',()=>{
  for(const [level,min,max,duration] of [['easy',4,5,3],['normal',2,3,6],['hard',2,2,9],['unknown',2,3,6]]) {
    for(let seed=1;seed<=20;seed++) {
      const c=controller(seed*7919,level);
      let n=0;
      while(!shots(c.events)&&n<8){c.run(1,12,{x:0});n++;}
      assert(n>=min&&n<=max,level+' reaction '+n);
      c.run(duration);
      assert.equal(c.bot.state,'search');
      assert.equal(shots(c.events),1);
      c.run(1);assert.equal(c.bot.state,'patrol');
    }
  }
});
test('search follows the last visible side briefly and never interacts from memory',()=>{
  for(const side of [-1,1]){
    const c=controller();
    c.run(3,7,{x:side*0.55});
    const n=c.events.length;c.run(6);
    const turns=c.events.slice(n).filter(e=>e.id===1&&e.action===2);
    assert(turns.length>0 && turns.every(e=>Math.sign(e.x-490)===side));
    assert.equal(shots(c.events),0);
    c.run(1);assert(!c.down.has(1));
    c.run(1,7,{x:side*0.4});c.run(1);
    assert.equal(c.bot.state,'patrol','a flash must not start a search');
  }
});
test('switching difficulty cancels pending input, forgetting the previous observation',()=>{
  const gl=screen(),events=[],p=newPilot(gl,e=>events.push(e),()=>{});
  gl.boxes=[center];p.layout(layout);p.toggle(true,'hard');
  p.frame(0,0,true,true);p.frame(160,0,true,true);assert.equal(shots(events),1);
  p.toggle(true,'easy');
  assert.deepEqual(events.slice(-2).map(e=>e.action),[0,0]);
  for(let t=170;t<=490;t+=160)p.frame(t,0,true,true);
  assert.equal(shots(events),1);
  p.frame(650,0,true,true);p.frame(810,0,true,true);
  assert.equal(shots(events),2);
});

// A succession of asymmetric grey panels represents a walk; it contains no red cues.
function walkFrames() {
  const gl=screen(),sense=new FrameSense();
  const frame=(i,light=0)=>{
    gl.color=35+light;gl.boxes=[];
    for(let col=0;col<16;col++) {
      const v=40+((i*53+col*29+i*col*17)%165)+light;
      gl.boxes.push([272+col*16,204,16,72,v,v,v]);
    }
    return sense.sample(gl);
  };
  return {frame,sense};
}
test('familiar views in sequence lead to one detour and a forward commitment',()=>{
  const {frame}=walkFrames();
  const c=controller(71);
  let hits=0,turns=0,commits=0;
  for(let i=0;i<40;i++) {
    const {delta,cue}=frame(i%20,i>=20?3:0);
    if(cue?.revisit){hits++;assert.equal(i,22);}
    c.run(1,delta,cue);
    if(c.bot.state==='detour')turns++;
    if(c.bot.state==='commit')commits++;
  }
  assert.deepEqual({hits,turns,commits,shots:shots(c.events)},{hits:1,turns:4,commits:6,shots:0});
});
test('static, reversed, expired and reset sequences never request a detour',()=>{
  for(const variant of ['static','reverse','expired','reset','interrupted']) {
    const {frame,sense}=walkFrames();
    const check=i=>assert(!frame(i).cue?.revisit,variant+' '+i);
    for(let i=0;i<20;i++)check(i);
    if(variant==='reset')sense.reset();
    if(variant==='static'||variant==='expired')for(let i=0;i<170;i++)check(19);
    if(variant==='static')continue;
    if(variant==='reverse'){for(let i=19;i>=0;i--)check(i);}
    else if(variant==='interrupted'){for(const i of [0,1,18,3,4])check(i);}
    else for(let i=0;i<10;i++)check(i);
  }
});
