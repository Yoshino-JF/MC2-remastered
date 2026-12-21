//! Standalone differential and timing fixtures. Excluded from shipped modules.
use crate::cpu::{Cpu,inst::*};
use crate::mem::{Memory,GUEST_MASK};
use std::cell::RefCell;
use std::hint::black_box;

thread_local! { static RAM: RefCell<Memory> = RefCell::new(Memory::new()); }

fn make(insts: Vec<Inst>, arm: bool) -> Block {
    let step=if arm {4} else {2};
    let end=0x1000 + insts.len() as u32 * step;
    Block { end, arm, hot:Default::default(), insts:insts.into_iter().enumerate()
        .map(|(i,inst)|Decoded { pc:0x1000 + i as u32*step, cond:COND_AL, inst }).collect() }
}
fn heat(block:&mut Block){
    for _ in 0..2048 { block.hot.visit(&block.insts); }
}
fn alu(op:Alu, rd:u8, rn:u8, op2:Op2, s:bool) -> Inst {Inst::Alu{op,rd,rn,op2,s}}
fn addr(rn:u8,off:i32) -> Addr {Addr::Imm{rn,off,pre:true,wb:false}}

#[no_mangle]
pub extern "C" fn validate_hot() -> u32 {
    #[link(wasm_import_module="env")]
    extern "C" { fn test_failure(p:*const u8,n:usize); }
    std::panic::set_hook(Box::new(|info| {
        let text=info.to_string();
        unsafe { test_failure(text.as_ptr(),text.len()) }
    }));
    RAM.with_borrow_mut(|mem| {
        let mut seed=0x7214af23u32;
        let mut next=|| { seed=seed.wrapping_mul(1664525).wrapping_add(1013904223);seed };
        let mut cases=0;
        for group in 0..64 {
            let mut seq=vec![Inst::Nop];
            for i in 0..28 {
                let x=next();
                let rd=(x%11) as u8;
                let rn=((x>>9)%11) as u8;
                let rm=((x>>16)%11) as u8;
                let vd=(x&31) as u8;
                let vn=(x>>8&31) as u8;
                let vm=(x>>16&31) as u8;
                let rhs=match i%8 {
                    0=>Op2::Reg(rm), 1=>Op2::Shift(rm,Sh::Asr,31), 2=>Op2::Shift(rm,Sh::Lsl,5),
                    3=>Op2::Shift(rm,Sh::Lsr,8),4=>Op2::ImmC(x,true),
                    5=>Op2::ShiftReg(rm,Sh::Lsl,rn),6=>Op2::ShiftReg(rm,Sh::Lsr,rn),_=>Op2::Imm(x)
                };
                seq.push(match next()%6 {
                    0=>Inst::VMem{load:true,dbl:false,vd,a:addr(12,-3)},
                    1=>Inst::V2{op:[VOp::Add,VOp::Sub,VOp::Mul,VOp::Mla,VOp::Mls][(x%5) as usize],dbl:false,vd,vn,vm},
                    2=>Inst::Ld{sz:[Sz::B,Sz::H,Sz::W][(x%3) as usize],rt:rd,
                        a:Addr::Reg{rn:12,rm:11,add:x&128==0,sh:1,pre:true,wb:false}},
                    _=>alu([Alu::Add,Alu::Sub,Alu::Rsb,Alu::And,Alu::Orr,Alu::Eor,Alu::Mov][(x%7) as usize],
                           rd,rn,rhs,x&64==0),
                });
            }
            seq.push(alu(Alu::Cmp,0,4,Op2::Reg(8),true));
            seq.push(Inst::B{target:0xbeef0});
            let mut fast=make(seq, group%2==0);
            fast.insts.last_mut().unwrap().cond=group%14;
            let slow=Block{insts:fast.insts.clone(),arm:fast.arm,end:fast.end,hot:Default::default()};
            heat(&mut fast);
            assert_ne!(fast.hot.id,0);
            for j in 0..32 {
                let mut a=Cpu::new();a.thumb=!fast.arm;a.set_nzcv(next());
                for v in &mut a.r { *v=next(); }
                for v in &mut a.s { *v=((next() as i32) as f32 / 2147483648.0).to_bits(); }
                a.r[11]=4;a.r[12]=if j==0 {2} else {0x7001};
                for pos in [a.r[12].wrapping_sub(3),a.r[12]+8,a.r[12].wrapping_sub(8)] {
                    mem.w32(pos, ((next() as i32) as f32).to_bits());
                }
                let mut b=a.clone();
                let ref_pc=a.exec_block(mem,&slow);
                let jit_pc=b.exec_block(mem,&fast);
                assert_eq!(ref_pc,jit_pc);assert_eq!(a.r,b.r);assert_eq!(a.s,b.s);
                assert_eq!(a.cpsr(),b.cpsr());assert_eq!(a.fault,b.fault);
                cases+=1;
            }
        }
        // Last load straddles the guest boundary. Earlier writes must not be
        // committed twice when the interpreter takes over.
        let inc=alu(Alu::Add,1,1,Op2::Imm(1),false);
        let mut wrap=make(vec![inc;8],false);
        wrap.insts[7].inst=Inst::Ld{rt:2,sz:Sz::W,a:Addr::Lit(GUEST_MASK)};
        heat(&mut wrap);assert_ne!(wrap.hot.id,0);
        mem.w32(GUEST_MASK,0x0123abcd);
        let mut c=Cpu::new(); c.exec_block(mem,&wrap);
        assert_eq!(c.r[1],7);assert_eq!(c.r[2],0x0123abcd);
        for bad in [Inst::St{sz:Sz::B,rt:1,a:addr(0,0)},Inst::Bx{rm:1},
                    alu(Alu::Mov,1,1,Op2::Imm(1),true),alu(Alu::Adc,1,1,Op2::Imm(1),false),
                    alu(Alu::Add,1,15,Op2::Reg(1),false),alu(Alu::Mov,15,0,Op2::Reg(0),false),
                    alu(Alu::Mov,1,0,Op2::Shift(1,Sh::Rrx,1),false)] {
            let mut b=make(vec![bad;8],true); heat(&mut b);assert_eq!(b.hot.id,0);
        }
        let mut pred=make(vec![inc;7],false);pred.insts[3].cond=1;heat(&mut pred);assert_eq!(pred.hot.id,0);
        // The final ADDS kills all four flags. Its seven predecessors can be
        // translated, but it must still produce carry and zero on wraparound.
        let mut flags=make(vec![alu(Alu::Add,1,1,Op2::Imm(1),true);8],true);
        heat(&mut flags);assert_ne!(flags.hot.id,0);assert_eq!(flags.hot.end,7);
        let mut c=Cpu::new();c.r[1]=0xfffffff8;c.exec_block(mem,&flags);
        assert_eq!((c.r[1],c.n,c.z,c.c,c.v),(0,false,true,true,false));
        cases
    })
}

#[no_mangle]
pub extern "C" fn bench_hot(kind:u32, fast:u32, iterations:u32) -> u32 {
    RAM.with_borrow_mut(|mem| {
        let mut cpu=Cpu::new();
        let mut seq=Vec::new();
        cpu.r[12]=0x1000;
        for i in 0..12u8 {
            mem.w32(0x1000+4*i as u32,(0.001f32*(i+1) as f32).to_bits());
            cpu.s[i as usize]=(1.0f32/(i+1) as f32).to_bits();
            if kind==0 {
                seq.push(Inst::VMem{load:true,dbl:false,vd:20,a:addr(12,4*i as i32)});
                seq.push(Inst::V2{op:VOp::Mla,dbl:false,vd:14+i%4,vn:20,vm:i});
            } else {
                seq.push(alu(Alu::Add,i,(i+11)%12,Op2::Imm(0x43215678),false));
                seq.push(alu(Alu::Eor,i,i,Op2::Shift((i+6)%12,Sh::Lsl,5),false));
            }
        }
        let mut b=make(seq,false);
        if fast!=0 { heat(&mut b);assert_ne!(b.hot.id,0); }
        for _ in 0..iterations { black_box(cpu.exec_block(mem,black_box(&b))); }
        cpu.r[11]^cpu.s[14]
    })
}
