//! Diagnostic build only. Measure exclusive bridge categories on the render thread.
use std::cell::{Cell,RefCell};
use std::collections::HashMap;
use std::time::Instant;

#[derive(Clone, Copy, Default)]
struct Counts {
    run: u64, peak: u64, calls: u64, gl: u64, upload: u64, shader: u64,
    file: u64, reads: u64, bytes: u64,
}
thread_local!{
    static DATA: Cell<Counts> = Cell::new(Counts::default());
    static SAMPLES: RefCell<Vec<(u32,u32,u32)>> = RefCell::new(Vec::new());
}
pub fn reset(){
    DATA.with(|c|c.set(Counts::default()));
    SAMPLES.with(|s|s.borrow_mut().clear());
}
#[cfg(rd_compare_timing)]
mod compare_timing {
    use super::*;
    #[derive(Clone, Copy, Default)]
    struct Sample { base:u64, slow:u64, exits:u64, ns:u64, clock:u64, samples:u64 }
    thread_local!{static SAMPLE:Cell<Sample>=Cell::new(Sample::default());}
    fn fast(_e:&crate::Emu)->u64{
        #[cfg(rd_compare_probe)]
        return _e.native.as_ref().unwrap().compare_count();
        #[cfg(not(rd_compare_probe))]
        return 0;
    }
    pub fn begin_compare(e:&crate::Emu){
        SAMPLE.with(|c|c.set(Sample{base:fast(e),..Default::default()}));
    }
    pub fn exit(){
        SAMPLE.with(|c|{let mut s=c.get();s.exits+=1;c.set(s);});
    }
    pub fn compare(call:impl FnOnce()->i32)->i32{
        SAMPLE.with(|c|{
            let mut s=c.get();s.slow+=1;
            if s.slow%127!=0 {c.set(s);return call()}
            let a=Instant::now();
            let b=Instant::now();
            let result=std::hint::black_box(call());
            let end=Instant::now();
            s.samples+=1;
            s.clock+=b.duration_since(a).as_nanos() as u64;
            s.ns+=end.duration_since(b).as_nanos() as u64;
            c.set(s);result
        })
    }
    pub fn comparison(e:&crate::Emu)->String{
        let s=SAMPLE.with(Cell::get);
        format!(" cmpFast={} cmpSlow={} exits={} nsSum={} timerSum={} cmpSamples={}",
            fast(e)-s.base,s.slow,s.exits,s.ns,s.clock,s.samples)
    }
}
#[cfg(rd_compare_timing)]
pub use compare_timing::*;
pub fn cpu(t:Instant,pc:u32,lr:u32,rc:i32){
    let dt=t.elapsed().as_nanos() as u64;
    DATA.with(|c|{
        let mut d=c.get();d.run+=dt;d.peak=d.peak.max(dt);d.calls+=1;c.set(d);
        if d.calls%31==0 {
            SAMPLES.with(|s|s.borrow_mut().push((pc,lr,rc as u32)));
        }
    });
}
// Count sampled exits separately. Import frequency and guest execution time differ.
pub fn hotspots(emu:&crate::Emu)->String{
    let mut counts:[HashMap<u32,usize>;3]=Default::default();
    SAMPLES.with(|s|for &(pc,lr,rc) in s.borrow().iter(){
        if rc==5{
            *counts[0].entry(pc).or_default()+=1;
            *counts[1].entry(lr&!1).or_default()+=1;
        }else{*counts[2].entry(pc).or_default()+=1;}
    });
    let mut result=String::new();
    for (label,group) in ["host","caller","budget"].iter().zip(counts){
        let mut rows:Vec<_>=group.into_iter().collect();
        rows.sort_unstable_by_key(|&(pc,n)|(std::cmp::Reverse(n),pc));
        result+=&format!(" {label}=");
        for (pc,n) in rows.into_iter().take(4){
            let symbol=emu.symbolize(pc);
            let safe:String=symbol.chars().filter(|c|c.is_ascii_graphic()).take(80).collect();
            result+=&format!("{safe}:{n},");
        }
    }
    result
}
pub fn file(t:Instant,bytes:usize){
    let dt=t.elapsed().as_nanos() as u64;
    DATA.with(|c|{let mut d=c.get();d.file+=dt;d.reads+=1;d.bytes+=bytes as u64;c.set(d);});
}
pub fn gl(t:Instant,name:&str){
    let dt=t.elapsed().as_nanos() as u64;
    DATA.with(|c|{
        let mut d=c.get();d.gl+=dt;
        match name{
            "glTexImage2D"|"glTexSubImage2D"|"glCompressedTexImage2D"|"glCompressedTexSubImage2D"|
            "glBufferData"|"glBufferSubData"=>d.upload+=dt,
            "glCompileShader"|"glLinkProgram"=>d.shader+=dt,
            _=>{}
        }
        c.set(d);
    });
}
pub fn summary(frame:u32,ticks:u64,parts:[Instant;6])->Option<String>{
    let total=parts[5].duration_since(parts[0]).as_micros();
    // Keep the paired loading samples even when the optimized path beats 35 ms.
    if total<35_000 && frame%600!=0 && !(cfg!(rd_compare_timing) && ticks>=20_000_000){return None}
    let us=|i:usize|parts[i+1].duration_since(parts[i]).as_micros();
    let d=DATA.with(Cell::get);
    Some(format!("RD_LOAD f={frame} total={total} render={} background={} save={} audioStatus={} swap={} ticks={ticks} cpu={} peak={} slices={} gl={} upload={} shader={} file={} reads={} bytes={}",
        us(0),us(1),us(2),us(3),us(4),d.run/1000,d.peak/1000,d.calls,d.gl/1000,
        d.upload/1000,d.shader/1000,d.file/1000,d.reads,d.bytes))
}
