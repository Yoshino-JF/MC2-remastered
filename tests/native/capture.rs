//! Offline test instrumentation only. Inserted into an isolated copy of the interpreter.
//! Record original bytes before first access, including writes. Never ship captures.
use crate::{cpu::Cpu, mem::{Memory,GUEST_MASK}};
use std::{cell::RefCell,collections::{BTreeMap,BTreeSet}, fmt::Write};

const START:[u32;4]=[4989176,4651050,3321160,3992806];
const LIMIT:[u32;4]=[4989300,4651248,3321240,3993200];
struct Window {
    kind:usize, initial:Cpu, blocks:u32, ops:u32,
    code:BTreeSet<u32>, chunks:BTreeMap<u32,[u8;32]>,
}
#[derive(Default)]
struct Recorder { hits:[u32;4], current:Option<Window> }
thread_local! {static TRACE:RefCell<Recorder>=RefCell::new(Recorder::default());}

pub fn touch(buf:&[u8],a:u32,n:u32) {
    TRACE.with(|trace| {
        if let Some(w)=trace.borrow_mut().current.as_mut() {
            for p in [a,a.wrapping_add(n-1)] {
                let base=p&GUEST_MASK&!31;
                if w.chunks.len()<400 {
                    w.chunks.entry(base).or_insert_with(||buf[base as usize..base as usize+32].try_into().unwrap());
                }
            }
        }
    });
}
pub fn before(c:&Cpu,m:&Memory,end:u32,n:u32) {
    if !c.thumb{return}
    TRACE.with(|trace|{
        let mut t=trace.borrow_mut();
        if t.current.is_none(){
            let Some(k)=START.iter().position(|&p|p==c.pc) else{return};
            t.hits[k]=t.hits[k].saturating_add(1);
            if !matches!(t.hits[k],1|31|211|1103|4099|10007|50021|120011){return}
            t.current=Some(Window{kind:k,initial:c.clone(),blocks:0,ops:0,code:BTreeSet::new(),chunks:BTreeMap::new()});
        }
        if let Some(w)=&mut t.current{
            w.blocks+=1; w.ops+=n;
            for a in (c.pc..end).step_by(2){w.code.insert(a);}
            for a in ((c.pc&!31)..end+4).step_by(32) {
                w.chunks.entry(a).or_insert_with(||m.slice(a,32).try_into().unwrap());
            }
        }
    });
}
fn state(s:&mut String,c:&Cpu,pc:u32){
    for &v in c.r[..15].iter().chain([pc].iter()).chain(c.s.iter()).chain([c.cpsr(),c.fpscr].iter()){
        write!(s," {v:08x}").unwrap();
    }
}
pub fn after(c:&Cpu,m:&Memory,next:u32)->Option<String>{
    TRACE.with(|trace|{
        let mut t=trace.borrow_mut();
        let w=t.current.as_ref()?;
        let k=w.kind;
        if c.thumb && (START[k]..LIMIT[k]).contains(&next) && w.blocks<512 && w.chunks.len()<395 {return None}
        let w=t.current.take()?;
        if !c.thumb || w.code.contains(&next) || w.chunks.len()>=395 || c.fault.is_some(){return None}
        let mut s=format!("RD1 {} {} {} {}",k,w.blocks,w.ops,w.chunks.len());
        state(&mut s,&w.initial,w.initial.pc);
        state(&mut s,c,next);
        for (a,bytes) in w.chunks {
            write!(s," {a:08x} ").unwrap();
            for v in bytes {write!(s,"{v:02x}").unwrap()}
            s.push(' ');
            for v in m.slice(a,32){write!(s,"{v:02x}").unwrap()}
        }
        Some(s)
    })
}
