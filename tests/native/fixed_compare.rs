//! Single-threaded Android control/fast replay. Keep exact frame values in memory.
use std::cell::{Cell,RefCell};

#[derive(Clone,Copy,Debug,Default,PartialEq,Eq)]
struct Frame {
    input:u64, render:u64, background:u64, gl:u64, polls:u32, extra:u32, bytes:usize, audio:u64,
}
thread_local! {
    static STAGE:Cell<u32>=const{Cell::new(0)};
    static AUDIO:Cell<u64>=const{Cell::new(0)};
    static REFERENCE:RefCell<Vec<Frame>>=const{RefCell::new(Vec::new())};
}
pub fn begin(){
    STAGE.with(|s|s.set(s.get()+1));
    AUDIO.with(|s|s.set(0));
}
pub fn fast()->bool{STAGE.with(|s|s.get()==2)}
pub fn audio(op:&str,id:i32,arg:i32){
    AUDIO.with(|s|{
        let mut h=s.get();
        for b in op.bytes().chain(id.to_le_bytes()).chain(arg.to_le_bytes()){
            h=(h^u64::from(b)).wrapping_mul(1099511628211);
        }
        s.set(h);
    });
}
pub fn packet(frame:u32)->u64{
    for (t,x,y) in [(155,400u64,240u64),(400,726,86),(1500,715,430)]{
        if frame==t || frame==t+6{return ((if frame==t{2}else{1})<<20)|(x<<10)|y}
    }
    0
}
pub struct Trace {
    initial:u32, init_ticks:u64, last:u64, previous_fast:u64, divergent:u32, state_diff:u32,
    heavy:u32, peak:u64, frames:u32, fast:bool,
}
impl Trace {
    pub fn new(initial:u32,init_ticks:u64)->Self{
        Self{initial,init_ticks,last:init_ticks,previous_fast:0,divergent:0,state_diff:0,
            heavy:0,peak:0,frames:0,fast:fast()}
    }
    pub fn record(&mut self,f:u32,before:u64,render:u64,end:u64,gl:u64,polls:u32,
                  extra:u32,bytes:usize,count:u64)->Option<String>{
        let row=Frame{input:before-self.last,render:render-before,background:end-render,
            gl,polls,extra,bytes,audio:AUDIO.with(Cell::get)};
        let hits=count-self.previous_fast;
        self.previous_fast=count;
        self.last=end;
        self.frames+=1;
        self.peak=self.peak.max(hits);
        if row.render>=20_000_000{self.heavy+=1}
        let mut detail=String::new();
        REFERENCE.with(|r|{
            if !self.fast{r.borrow_mut().push(row);return}
            let old=r.borrow().get((f-1) as usize).copied();
            if old!=Some(row){
                self.divergent+=1;
                let other=old.is_none_or(|v|(v.gl,v.polls,v.extra,v.bytes,v.audio)!=(gl,polls,extra,bytes,row.audio));
                if other{self.state_diff+=1}
                if self.divergent<=3 || (other && self.state_diff==1){detail=format!(" old={old:?}")}
            }
        });
        if f==1 || f%200==0 || row.render>=20_000_000 || !detail.is_empty(){
            Some(format!("RD_LOAD PAIR fast={} f={f} hits={hits} row={row:?}{detail}",self.fast))
        }else{None}
    }
    pub fn finish(self,f:u32,final_save:u32,status:String)->String{
        format!("RD_LOAD CHECK fast={} f={f} records={} ref={} init={} end={} saves={:08x}/{:08x} diff={} stateDiff={} heavy={} peak={} hits={} {}",
            self.fast,self.frames,REFERENCE.with(|r|r.borrow().len()),self.init_ticks,self.last,self.initial,
            final_save,self.divergent,self.state_diff,self.heavy,self.peak,self.previous_fast,status)
    }
}
