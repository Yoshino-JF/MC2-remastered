import fs from 'node:fs';
import assert from 'node:assert/strict';
const lines=file=>fs.readFileSync(file,'utf8').trim().split(/\r?\n/);
const wasm=(await WebAssembly.instantiate(fs.readFileSync('out/dyn-host/baseline.wasm'))).instance.exports;
const native=lines('out/dyn-host/ns.txt').map(row=>row.split(' ').map(Number));
const samples=lines(process.argv[2]);
assert.equal(native.length,samples.length);
const median=ns=>ns.sort((a,b)=>a-b)[Math.floor(ns.length/2)];
const groups=[[],[],[],[]];
for(const [id,row] of samples.entries()){
  const [tag,k,blocks,ops,n,...state]=row.split(' ');
  assert.equal(tag,'RD1');
  assert.equal(state.length,164+3*n);
  const [order,kind,count,jit]=native[id];
  assert.deepEqual([order,kind,count],[id,+k,+ops]);
  assert.ok(Number.isFinite(jit)&&jit>0);
  const bytes=new Uint8Array(wasm.memory.buffer,wasm.input(),4*(164+17*n));
  const words=new Uint32Array(bytes.buffer,bytes.byteOffset,bytes.length/4);
  for(let i=0;i<164;i++)words[i]=parseInt(state[i],16);
  for(let i=0;i<n;i++){
    const p=164+17*i, from=164+3*i;
    words[p]=parseInt(state[from],16);
    bytes.set(Buffer.from(state[from+1]+state[from+2],'hex'),4*(p+1));
  }
  wasm.prepare(+blocks,+n);
  assert.equal(wasm.bench(1),1,'cold replay '+id);
  const reps=Math.max(500,Math.floor(150000/ops));
  const times=[];
  for(let i=0;i<9;i++){
    const begin=performance.now();
    const ok=wasm.bench(reps);
    const ns=(performance.now()-begin)*1e6/reps;
    assert.equal(ok,1,'warm replay '+id);
    if(i>=2)times.push(ns);
  }
  groups[k].push([median(times),jit]);
}
console.log('PASS Wasm baseline reproduced all '+samples.length+' original windows');
for(const [k,g] of groups.entries()){
  assert.ok(g.length>=1,'missing sample group '+k);
  const totals=g.reduce(([a,b],[w,j])=>[a+w,b+j],[0,0]);
  console.log('group',k,'samples',g.length,'Wasm ns',totals[0].toFixed(0),'JIT ns',totals[1].toFixed(0),'ratio',(totals[0]/totals[1]).toFixed(2));
}
