// Build from a clean, pinned checkout. Only the temporary staging copy is changed.
import fs from 'node:fs';
import path from 'node:path';
const dir=path.resolve(process.argv[2],'src');
if(fs.existsSync(dir))throw Error('Engine staging directory must be new');
fs.cpSync('.tools/reference/mc2-runtime/engine/src',dir,{recursive:true});
fs.copyFileSync('native/hot.rs',path.join(dir,'cpu/hot.rs'));
function edit(file,pairs){
  const p=path.join(dir,file==='game'? '':'cpu',file+'.rs');
  let s=fs.readFileSync(p,'utf8').replaceAll('\r\n','\n');
  for(const [key,replacement] of pairs){
    if(s.split(key).length!==2)throw Error('Upstream CPU source changed: '+key);
    s=s.replace(key,()=>replacement);
  }
  fs.writeFileSync(p,s);
}
// Step zero is private to the touch-only 800x480 player. Leave explicit
// scans, other resolutions, pointer-lock and bot sessions unchanged.
edit('game',[
  ['    let step = step.max(2);',
   '    let phone = step == 0 && w == 800 && h == 480;\n    let step = if phone { 40 } else { step.max(2) };'],
  ['            if let Some((hit, root)) = collide_any(emu, collide, &roots, x as f32, y as f32) {',
   `            if phone && !matches!((x,y),
                (20|60|100,20) | (20|620,60) | (380,220|420) |
                (740,260) | (700|740|780,340|380|420) | (20|60|100|740|780,460) |
                (60|140|220,300|340|380|420)) {
                x += step;
                continue;
            }
            if let Some((hit, root)) = collide_any(emu, collide, &roots, x as f32, y as f32) {`]
]);
edit('inst',[['pub struct Block {','pub struct Block {\n    pub hot: super::hot::Plan,']]);
for(const name of ['arm','thumb'])
  edit(name,[['Block { insts, end: pc,','Block { hot: Default::default(), insts, end: pc,']]);
const dispatch=fs.readFileSync('native/dispatch.rs','utf8');
edit('mod',[
  ['pub mod arm;','pub mod arm;\npub mod hot;'],
  ['        &self.blocks[idx as usize]', '        let block=&mut self.blocks[idx as usize];\n        block.hot.visit(&block.insts);\n        block'],
  ['self.exec(mem, d, blk.arm)','self.exec(mem, d, arm)'],
  ['        let pcoff = if blk.arm { 8 } else { 4 };\n        for d in blk.insts.iter() {',dispatch],
  ['        blk.end\n    }','        end\n    }'],
]);
