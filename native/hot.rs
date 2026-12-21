//! Lower a contiguous, side-effect-free part of a frequently executed ARM or
//! Thumb block to a tiny Wasm function. No PC addresses or game-specific data.
//! The function keeps tentative results in locals. Guest memory is read-only,
//! and the register commit is strictly after every guard.
use super::{inst::*, Cpu, Memory};
use crate::mem::GUEST_MASK;

#[link(wasm_import_module = "env")]
extern "C" {
    fn js_compile(ptr: *const u8, len: usize) -> u32;
    fn js_run(id: u32, r: *mut u32, s: *mut u32, guest: *const u8, count: u32) -> u32;
}

#[derive(Default)]
pub struct Plan {
    visits: u16,
    pub start: u8,
    pub end: u8,
    pub id: u32,
}
impl Plan {
    #[inline]
    pub fn visit(&mut self, code: &[Decoded]) {
        if self.visits < 2048 && code.len() >= 7 {
            self.visits += 1;
            if self.visits == 2048 { self.compile(code); }
        }
    }

    #[cold]
    fn compile(&mut self, code: &[Decoded]) {
        if code.len() > 64 { return; }
        let mut best = 0..0;
        let mut first = 0;
        let mut flags = false;
        for (i, d) in code.iter().enumerate() {
            if d.cond != COND_AL || !eligible(d.inst) {
                first = i + 1;
                flags = false;
                continue;
            }
            flags |= matches!(d.inst, Inst::Alu { s: true, .. });
            // A discarded S result is legal only before an unconditional NZCV
            // overwrite which cannot consume carry. Leave that op interpreted.
            let dead = !flags || code.get(i + 1).is_some_and(overwrites_flags);
            if dead && i + 1 - first > best.len() { best = first..i+1; }
        }
        if best.len() < 7 { return; }
        let bytes = module(&code[best.clone()]);
        self.id = unsafe { js_compile(bytes.as_ptr(), bytes.len()) };
        self.start = best.start as u8;
        self.end = best.end as u8;
    }

    pub fn run(&self, cpu: &mut Cpu, mem: &Memory) -> bool {
        // The synchronous host dispatch cannot grow memory or reenter the CPU.
        unsafe { js_run(self.id, cpu.r.as_mut_ptr(), cpu.s.as_mut_ptr(), mem.host_ptr(),
                        (self.end - self.start) as u32) == 1 }
    }
}

fn operand(o: Op2) -> bool {
    matches!(o, Op2::Imm(_) | Op2::ImmC(..) | Op2::Reg(0..=14) |
        Op2::Shift(0..=14, Sh::Lsl | Sh::Lsr | Sh::Asr, 1..=31) |
        Op2::ShiftReg(0..=14, Sh::Lsl | Sh::Lsr, 0..=14))
}
pub(super) fn overwrites_flags(d: &Decoded) -> bool {
    d.cond == COND_AL && matches!(d.inst, Inst::Alu {
        s: true, op: Alu::Add | Alu::Sub | Alu::Rsb | Alu::Cmp | Alu::Cmn, op2, ..
    } if operand(op2))
}
fn eligible(inst: Inst) -> bool {
    match inst {
        Inst::Alu { op: Alu::Add | Alu::Sub | Alu::Rsb | Alu::And | Alu::Eor |
                    Alu::Orr | Alu::Mov, rd: 0..=14, rn: 0..=14, op2, .. } => operand(op2),
        Inst::V2 { op: VOp::Add | VOp::Sub | VOp::Mul | VOp::Mla | VOp::Mls,
                   dbl: false, vd: 0..=31, vn: 0..=31, vm: 0..=31 } => true,
        Inst::VMem { load: true, dbl: false, vd: 0..=31, a } |
        Inst::Ld { sz: Sz::B | Sz::H | Sz::W, rt: 0..=14, a } =>
            matches!(a, Addr::Imm { rn: 0..=14, pre: true, wb: false, .. } |
                        Addr::Reg { rn: 0..=14, rm: 0..=14, sh: 0..=3, pre: true, wb: false, .. } |
                        Addr::Lit(_)),
        _ => false,
    }
}

fn size(out: &mut Vec<u8>, mut n: usize) {
    while n >= 128 { out.push(n as u8 | 128); n >>= 7; }
    out.push(n as u8);
}
fn section(out: &mut Vec<u8>, tag: u8, data: &[u8]) {
    out.push(tag); size(out, data.len()); out.extend_from_slice(data);
}

// Parameters r, s, guest. Locals 3..17 = integer registers, 18 = address,
// 19..50 = single precision registers. No guest-controlled instruction bytes.
#[derive(Default)]
struct Emit { body: Vec<u8>, dirty: u64 }
impl Emit {
    fn constant(&mut self, mut n: i32) {
        self.body.push(0x41);
        while !(-64..64).contains(&n) {
            self.body.push(n as u8 | 128);
            n >>= 7;
        }
        self.body.push(n as u8 & 127);
    }
    fn reg(&mut self, id: u8) {
        if self.dirty & (1 << id) != 0 {
            self.body.extend([0x20, id + 3]);
        } else {
            let fp = id >= 16;
            let offset = if fp { id - 16 } else { id };
            self.body.extend([0x20, fp as u8, if fp {0x2a} else {0x28}, 2, offset * 4]);
        }
    }
    fn set(&mut self, id: u8) {
        self.dirty |= 1 << id;
        self.body.extend([0x21, id + 3]);
    }
    fn rhs(&mut self, op: Op2) {
        match op {
            Op2::Imm(x) | Op2::ImmC(x, _) => self.constant(x as i32),
            Op2::Reg(r) => self.reg(r),
            Op2::Shift(r, sh, n) => {
                self.reg(r); self.constant(n.into());
                self.body.push(match sh { Sh::Lsl => 0x74, Sh::Asr => 0x75, _ => 0x76 });
            }
            Op2::ShiftReg(r, sh, rs) => {
                // Wasm masks to five bits. ARM uses eight bits and returns zero
                // for logical shifts of 32 or more. The S bit is dead here.
                self.reg(r); self.reg(rs);
                self.body.push(if sh == Sh::Lsl { 0x74 } else { 0x76 });
                self.constant(0); self.reg(rs); self.constant(0xe0);
                self.body.extend([0x71,0x45,0x1b]); // (rs & 224) == 0 ? shifted : 0
            }
        }
    }
    fn address(&mut self, a: Addr, bytes: u32) {
        match a {
            Addr::Lit(x) => self.constant(x as i32),
            Addr::Imm { rn, off, .. } => {
                self.reg(rn);
                if off != 0 { self.constant(off); self.body.push(0x6a); }
            }
            Addr::Reg { rn, rm, sh, add, .. } => {
                self.reg(rn); self.reg(rm);
                if sh != 0 { self.constant(sh.into()); self.body.push(0x74); }
                self.body.push(if add {0x6a} else {0x6b});
            }
        }
        self.constant(GUEST_MASK as i32);
        self.body.push(0x71);
        if bytes > 1 {
            self.body.extend([0x22, 18]); // local.tee address
            self.constant((GUEST_MASK - (bytes-1)) as i32);
            // A wrapping guest read must use the original split-load path.
            self.body.extend([0x4b, 0x04, 0x40, 0x41, 0, 0x0f, 0x0b, 0x20, 18]);
        }
        self.body.extend([0x20, 2, 0x6a]);
    }
    fn emit(&mut self, inst: Inst) {
        match inst {
            Inst::Alu { op, rd, rn, op2, .. } => {
                if op != Alu::Rsb && op != Alu::Mov { self.reg(rn); }
                self.rhs(op2);
                if op == Alu::Rsb { self.reg(rn); }
                if op != Alu::Mov {
                    self.body.push(match op {
                        Alu::Add => 0x6a, Alu::Sub | Alu::Rsb => 0x6b, Alu::And => 0x71,
                        Alu::Orr => 0x72, Alu::Eor => 0x73, _ => unreachable!(),
                    });
                }
                self.set(rd);
            }
            Inst::Ld { sz, rt, a } => {
                let (w,op) = match sz { Sz::B => (1,0x2d), Sz::H => (2,0x2f), _ => (4,0x28) };
                self.address(a,w); self.body.extend([op,0,0]); self.set(rt);
            }
            Inst::VMem { vd, a, .. } => {
                self.address(a,4); self.body.extend([0x2a,0,0]); self.set(vd+16);
            }
            Inst::V2 { op, vd, vn, vm, .. } => {
                if matches!(op,VOp::Mla|VOp::Mls) { self.reg(vd+16); }
                self.reg(vn+16); self.reg(vm+16);
                match op {
                    VOp::Add => self.body.push(0x92), VOp::Sub => self.body.push(0x93),
                    VOp::Mul => self.body.push(0x94),
                    VOp::Mla => self.body.extend([0x94,0x92]),
                    VOp::Mls => self.body.extend([0x94,0x93]),
                    _ => unreachable!(),
                }
                self.set(vd+16);
            }
            _ => unreachable!(),
        }
    }
}
fn module(code: &[Decoded]) -> Vec<u8> {
    let mut m = b"\0asm\x01\0\0\0".to_vec();
    section(&mut m,1,&[1,0x60,3,0x7f,0x7f,0x7f,1,0x7f]);
    section(&mut m,2,&[1,1,b'e',1,b'm',2,0,0]); // import e.m (memory)
    section(&mut m,3,&[1,0]);
    section(&mut m,7,&[1,1,b'f',0,0]);
    let mut e = Emit::default();
    e.body.extend([2,16,0x7f,32,0x7d]);
    for d in code { e.emit(d.inst); }
    for id in 0..48u8 {
        if e.dirty & (1 << id) == 0 { continue; }
        let fp = id >= 16;
        let offset = if fp { id - 16 } else { id };
        e.body.extend([0x20,fp as u8,0x20,id+3,if fp {0x38} else {0x36},2,offset*4]);
    }
    e.body.extend([0x41,1,0x0b]);
    let mut functions=vec![1];
    size(&mut functions,e.body.len()); functions.extend(e.body);
    section(&mut m,10,&functions);
    m
}
