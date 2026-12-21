//! Benchmark the original Rust/Wasm decoder against its own captured output.
#[path="../../.tools/reference/mc2-runtime/engine/src/cpu/mod.rs"] pub mod cpu;
#[path="../../.tools/reference/mc2-runtime/engine/src/mem.rs"] pub mod mem;
use cpu::{BlockCache,Cpu};
use mem::Memory;
use std::cell::RefCell;
struct Chunk { address:u32, before:[u8;32], after:[u8;32] }
struct Runner { mem:Memory, cache:BlockCache, start:Cpu, end:Cpu, blocks:usize, chunks:Vec<Chunk>, dirty:Vec<usize> }
thread_local! {
    static RUNNER: RefCell<Runner> = RefCell::new(Runner{mem:Memory::new(),cache:BlockCache::new(0,0),
        start:Cpu::new(),end:Cpu::new(),blocks:0,chunks:vec![],dirty:vec![]});
}
fn state(values:&[u32])->Cpu{
    let mut c=Cpu::new();
    c.r.copy_from_slice(&values[..16]);
    c.pc=c.r[15];
    c.s.copy_from_slice(&values[16..80]);
    c.set_nzcv(values[80]);
    c.q=values[80]&(1<<27)!=0;
    c.thumb=values[80]&32!=0;
    c.fpscr=values[81];
    c
}
static mut INPUT:[u32;164+400*17]=[0;164+400*17];
#[no_mangle]
pub fn input()->*mut u32{std::ptr::addr_of_mut!(INPUT).cast()}
#[no_mangle]
pub fn prepare(blocks:usize,n:usize){
    assert!(n<=400 && blocks>0 && blocks<=512);
    let v=unsafe{std::slice::from_raw_parts(input(),164+n*17)};
    RUNNER.with(|r|{
        let r=&mut *r.borrow_mut();
        for c in r.chunks.drain(..){r.mem.write_bytes(c.address,&[0;32]);}
        r.dirty.clear();
        r.start=state(v);r.end=state(&v[82..]);r.blocks=blocks;
        r.cache=BlockCache::new(r.start.pc,r.start.pc+4096);
        for chunk in v[164..].chunks_exact(17){
            let address=chunk[0];
            let b=unsafe{std::slice::from_raw_parts(chunk[1..].as_ptr().cast::<u8>(),64)};
            let before:[u8;32]=b[..32].try_into().unwrap();
            let after:[u8;32]=b[32..].try_into().unwrap();
            if before!=after {r.dirty.push(r.chunks.len())}
            r.mem.write_bytes(address,&before);
            r.chunks.push(Chunk{address,before,after});
        }
    })
}
#[no_mangle]
pub fn bench(reps:u32)->bool{
    RUNNER.with(|r|{
        let r=&mut *r.borrow_mut();
        let mut c=Cpu::new();
        for _ in 0..reps{
            for &j in &r.dirty{
                let chunk=&r.chunks[j];
                r.mem.write_bytes(chunk.address,&chunk.before);
            }
            c=r.start.clone();
            for _ in 0..r.blocks{
                let b=r.cache.get(&r.mem,c.pc,c.thumb);
                c.pc=c.exec_block(&mut r.mem,b);
                if c.fault.is_some(){return false}
            }
        }
        c.r[15]=c.pc;
        c.r==r.end.r && c.s==r.end.s && c.cpsr()==r.end.cpsr() && c.fpscr==r.end.fpscr &&
            r.chunks.iter().all(|a|r.mem.slice(a.address,32)==a.after)
    })
}
