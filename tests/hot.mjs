import assert from 'node:assert/strict';
import {readFileSync} from 'node:fs';
import {hotHost} from '../app/web/hot.js';
const module=new WebAssembly.Module(readFileSync(process.argv[2]));
let instance;
const host=hotHost(()=>instance.exports.memory);
const env=Object.fromEntries(WebAssembly.Module.imports(module).map(({name})=>
  [name,host[name]??(()=>{throw Error('Unexpected host call '+name)})]));
env.test_failure=(p,n)=>{throw Error(new TextDecoder().decode(new Uint8Array(instance.exports.memory.buffer,p,n)))};
instance=new WebAssembly.Instance(module,{env});
const {validate_hot,bench_hot}=instance.exports;
assert.equal(validate_hot(),2048);
const stats=host.stats();
assert.equal(stats.hotBlocks,66);
assert.equal(stats.hotRejected,0);
assert.ok(stats.hotFallbacks>=1 && stats.hotOps>0);
console.log('PASS translated and interpreted CPU results matched in 2048 cases; wraparound and unsupported instructions checked',stats);
const median=values=>values.sort((a,b)=>a-b)[Math.floor(values.length/2)];
for(const kind of [0,1]){
  const times=[[],[]];
  for(let run=0;run<11;run++){
    const results=[];
    for(const fast of (run%2?[0,1]:[1,0])){
      const t=performance.now();
      results.push(bench_hot(kind,fast,160000));
      const elapsed=performance.now()-t;
      if(run>=2)times[fast].push(elapsed);
    }
    assert.equal(results[0],results[1]);
  }
  const [original,hot]=times.map(median);
  console.log('Synthetic '+(kind?'integer':'float')+' block, median of 9, interpreter '+original.toFixed(2)+' ms, translated '+hot.toFixed(2)+' ms, '+(original/hot).toFixed(2)+'x');
}
