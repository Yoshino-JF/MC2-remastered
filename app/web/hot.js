// Each worker owns one engine memory and its own bounded code cache.
// Never accept modules over the network or from imported game archives.
export function hotHost(memory) {
  const blocks=[null],known=new Map();
  let ops=0, fallbacks=0, rejected=0, compileMs=0, reused=0, bytes=0, capped=0;
  return {
    js_compile(ptr,len) {
      if(rejected>=3 || len<=0 || len>8192)return 0;
      const start=performance.now();
      try{
        const mem=memory();
        const code=new Uint8Array(mem.buffer,ptr,len);
        // A compiled function only depends on its emitted bytes and this
        // worker's memory. Register pointers are provided on each call.
        const key=String.fromCharCode(...code);
        if(known.has(key)){reused++;return known.get(key);}
        if(blocks.length>1024 || bytes+len>1024*1024){capped++;return 0;}
        const module=new WebAssembly.Module(code);
        const run=new WebAssembly.Instance(module,{e:{m:mem}}).exports.f;
        if(typeof run!=='function')throw Error('Missing translated function');
        blocks.push(run);bytes+=len;known.set(key,blocks.length-1);return blocks.length-1;
      }catch{
        rejected++;return 0;
      }finally{compileMs+=performance.now()-start;}
    },
    js_run(id,r,s,base,n) {
      const fn=blocks[id];
      if(fn && fn(r,s,base)===1){ops+=n;return 1;}
      fallbacks++;return 0;
    },
    stats(){
      return {hotBlocks:blocks.length-1,hotOps:ops,hotFallbacks:fallbacks,hotRejected:rejected,hotMs:Math.round(compileMs),
        hotReuse:reused,hotCapped:capped};
    }
  };
}
