import test from 'node:test';
import assert from 'node:assert/strict';
import {pathToFileURL} from 'node:url';
import {resolve} from 'node:path';
import {readFileSync} from 'node:fs';
const base=resolve(process.argv[2],'assets');
const load=name=>import(pathToFileURL(resolve(base,name+'.js')));
const {normalize,targets,overlaps,diameter,keys,hit,TouchRouter}=await load('touch-layout');
const {hotHost}=await load('hot');
const rect=(name,cx,cy,alpha=255)=>({name,cx,cy,x0:cx,y0:cy,x1:cx,y1:cy,alpha});
const camera=rect('Thumbstick_camera',380,220);
const original=[camera,rect('move_dead_zone',140,340),rect('Fire',740,380),rect('crouch',60,460),rect('iron_sight',740,460)];
const all=targets(original);
test('layout defaults to original and constrains corrupted saved values to the preview',()=>{
  const layout=normalize();
  assert(!overlaps(layout));assert.equal(layout.enabled,false);
  assert.deepEqual(normalize(null),layout);
  const corrupted=normalize({enabled:'yes',opacity:-1,fire:{x:1e10,y:-5,size:900},move:{x:NaN,y:NaN}});
  assert.equal(corrupted.enabled,false);assert.equal(corrupted.opacity,30);
  assert.equal(corrupted.fire.size,150);
  for(const k of keys){
    const {x,y}=corrupted[k],r=diameter(k,corrupted[k])/2;
    assert(x>=r&&y>=119+r&&x<=800-r&&y<=480-r);
  }
  layout.aim={...layout.fire};assert(overlaps(layout));
});
test('overlay follows active native controls, never overlaps a menu, QTE or cutscene',()=>{
  assert.deepEqual(Object.keys(all),keys);
  for(const flag of ['paused','qte','loadout','cutscene'])assert.deepEqual(targets(original,{[flag]:true}),{});
  assert.deepEqual(targets(original.slice(1)),{});
  assert.deepEqual(targets([camera,rect('Fire',400,400,0)]),{});
  assert.deepEqual(Object.keys(targets([camera,original[3]])),['crouch']);
});
test('resized move and fire can be held at once and remain anchored as the HUD changes',()=>{
  const config=normalize({move:{x:145,y:330,size:150},fire:{x:550,y:310,size:130}});
  const paints=[],router=new TouchRouter((...args)=>paints.push(args));
  const send=(action,x,y,id=0,active=all)=>router.route(config,active,camera,action,x,y,id);
  assert.equal(hit(config,all,609,310),'fire');
  assert.equal(hit(normalize({...config,fire:{x:550,y:310,size:70}}),all,609,310),null);
  assert.deepEqual(send(1,145,330),[140,340]);
  assert.deepEqual(send(1,550,310,1),[740,380]);
  assert.deepEqual(send(2,145,200),[140,278]);
  assert.deepEqual(send(2,525,308,1,{}),[715,378]);
  assert.deepEqual(send(0,-1,-1,1),[-1,-1]);assert.equal(router.down.size,1);
  assert.deepEqual(send(0,145,330),[140,340]);assert.equal(router.down.size,0);
  assert.deepEqual(paints.at(-1),['move',false,0,0]);
  assert.deepEqual(send(1,740,380),[380,220]); // no phantom hidden shot
  assert.deepEqual(send(2,720,380),[360,220]);
  router.reset();assert.deepEqual(send(1,714,420,0,{}),[714,420]);
});
test('original and edited taps retain direction, inactive points do not steal camera input',()=>{
  const config=normalize(),router=new TouchRouter(()=>{});
  for(const k of ['crouch','aim']){
    const {x,y}=config[k];
    for(const action of [1,2,0])assert.deepEqual(router.route(config,all,camera,action,x+5,y-10,0),[all[k].cx,all[k].cy]);
  }
  assert.deepEqual(router.route(config,{},null,1,268,423,0),[268,423]);
  assert.deepEqual(router.route(config,all,camera,1,450,211,0),[450,211]);
});
test('identical generated code uses one cache entry and works with different register arguments',()=>{
  const mem=new WebAssembly.Memory({initial:1});
  const bytes=new Uint8Array([0,97,115,109,1,0,0,0,1,7,1,96,2,127,127,1,127,3,2,1,0,7,5,1,1,102,0,0,10,6,1,4,0,32,0,11]);
  const host=hotHost(()=>mem);
  new Uint8Array(mem.buffer,0,bytes.length).set(bytes);
  const id=host.js_compile(0,bytes.length);
  assert(id>0);
  mem.grow(1);
  new Uint8Array(mem.buffer,256,bytes.length).set(bytes);
  assert.equal(host.js_compile(256,bytes.length),id);
  assert.equal(host.stats().hotReuse,1);assert.equal(host.stats().hotBlocks,1);
  assert.equal(host.js_run(id,1,3,0,10),1);assert.equal(host.js_run(id,0,3,0,10),0);
});
test('the reduced scan only runs on the compatible single player engine',()=>{
  const worker=readFileSync(resolve(base,'worker.js'),'utf8');
  assert.match(worker,/quickHud=useHot && !!clock && msg.phone && width===800 && height===480/);
  assert.match(worker,/quickHud \? hudScan\(0\) : hudScan\(clock\?40:12\)/);
  assert.match(readFileSync(resolve(base,'main.js'),'utf8'),/touchLayout.start\(document.getElementById\('mode'\).value==='solo'/);
});
