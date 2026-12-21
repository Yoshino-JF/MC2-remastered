//! Private desktop timing probe. Includes translated execution and JIT work
//! inside rd_run, excluding the subsequent host import dispatch.
use std::cell::Cell;
thread_local! {
    static STEP: Cell<(u64,u64,u64)> = const { Cell::new((0,0,0)) };
}
pub fn add(ns:u64) {
    STEP.with(|v| {
        let (total,peak,calls)=v.get();
        v.set((total+ns,peak.max(ns),calls+1));
    });
}
pub fn finish(frame:u32) {
    let (total,peak,calls)=STEP.with(|v|v.replace((0,0,0)));
    #[cfg(rd_jit_study)]
    unsafe {
        extern "C" {fn rd_jit_time(ns:u64);}
        rd_jit_time(total);
    }
    if total>=10_000_000 || frame%300==0 {
        eprintln!("CPU tick={frame} runUs={} maxCallUs={} calls={calls}",total/1000,peak/1000);
    }
}
