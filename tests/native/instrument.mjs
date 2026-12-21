import fs from 'node:fs';
import path from 'node:path';
if(!/^out\/capture-[0-9a-f]{32}$/.test(process.argv[2]))throw Error('expected isolated test directory');
const dest=path.resolve(process.argv[2],'src');
fs.cpSync('.tools/reference/mc2-runtime/engine/src',dest,{recursive:true});
fs.copyFileSync('tests/native/capture.rs',dest+'/capture.rs');
function edit(file,fn){
  const p=dest+'/'+file;
  fs.writeFileSync(p,fn(fs.readFileSync(p,'utf8').replaceAll('\r\n','\n')));
}
edit('lib.rs',s=>{
  const run='let next = self.cpu.exec_block(&mut self.mem, blk);';
  if(!s.includes(run))throw Error('unknown interpreter');
  return s.replace(run, 'capture::before(&self.cpu,&self.mem,blk.end,blk.insts.len() as u32);\n'+run+
    '\nif let Some(s)=capture::after(&self.cpu,&self.mem,next){self.plat.log(&s)}')+'\nmod capture;\n';
});
edit('mem.rs',s=>{
  let count=0;
  const result=s.replace(/pub fn [rw](8|16|32)\(.*?\{(?=\n)/g,(line,n)=>{
    count++;return line+'\n        crate::capture::touch(&self.buf,a,'+Number(n)/8+');';
  });
  if(count!==6)throw Error('unknown memory layout');
  return result;
});
