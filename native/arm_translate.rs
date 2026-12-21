//! Experimental offline ARMv7 -> AArch64 block compiler. No code execution,
//! allocation or game data here. Standalone until a host can handle fallback,
//! instruction budgets, cache invalidation and guest PC updates.
#![no_std]

#[panic_handler]
fn panic(_: &core::panic::PanicInfo) -> ! {
    loop { core::hint::spin_loop() }
}

struct Step { src: u32, dst: u32, delta: i32 }

// Accept only unconditional non-S ADD/SUB with an unrotated imm8. Thumb
// input consists of little-endian 32-bit instructions outside IT blocks.
// The caller must establish instruction boundaries and exclude IT state.
fn decode(word: u32, thumb: bool) -> Option<Step> {
    let (src, dst, add, imm) = if thumb {
        let add = match word & 0xf000_fff0 {
            0x0000_f100 => true,
            0x0000_f1a0 => false,
            _ => return None,
        };
        (word & 15, word >> 24 & 15, add, word >> 16 & 255)
    } else {
        let add = match word & 0xfff0_0f00 {
            0xe280_0000 => true,
            0xe240_0000 => false,
            _ => return None,
        };
        (word >> 16 & 15, word >> 12 & 15, add, word & 255)
    };
    if src > 12 || dst > 12 { return None; }
    Some(Step { src, dst, delta: if add { imm as i32 } else { -(imm as i32) } })
}

/// Write a leaf function taking a pointer to guest r0..r12 in x0. Returns
/// the output length in u32 words, or zero for whole-block fallback. Does
/// not touch the output on unsupported input. No reads or writes of NZCV.
///
/// # Safety
/// Input and output must be aligned, non-overlapping buffers valid for
/// count and capacity words respectively, stable throughout this call.
#[no_mangle]
pub unsafe extern "C" fn mc2_translate(
    input: *const u32, count: u32, thumb: u32, output: *mut u32, capacity: u32,
) -> u32 {
    if count == 0 || count > 64 || thumb > 1 || input.is_null() || output.is_null()
        || capacity < 3 * count + 1 { return 0; }
    let source = core::slice::from_raw_parts(input, count as usize);
    if source.iter().any(|&word| decode(word, thumb != 0).is_none()) { return 0; }
    let mut written = 0;
    let mut emit = |word| {
        output.add(written as usize).write(word);
        written += 1;
    };
    let mut pending: Option<Step> = None;
    // Constant folding is valid only when the second op overwrites the
    // same destination it reads, and no flags or intermediate state escape.
    for current in source.iter().map(|&w| decode(w, thumb != 0)).chain(core::iter::once(None)) {
        if let Some(mut previous) = pending {
            if let Some(ref next) = current {
                let sum = previous.delta + next.delta;
                if previous.dst == next.dst && next.src == next.dst && sum.unsigned_abs() < 4096 {
                    previous.delta = sum;
                    pending = Some(previous);
                    continue;
                }
            }
            emit(0xb940_0009 | (previous.src << 10)); // ldr w9, [x0, #src*4]
            let op = if previous.delta < 0 { 0x5100_0129 } else { 0x1100_0129 };
            emit(op | (previous.delta.unsigned_abs() << 10)); // add/sub w9, w9, #n
            emit(0xb900_0009 | (previous.dst << 10)); // str w9, [x0, #dst*4]
        }
        pending = current;
    }
    emit(0xd65f_03c0); // ret
    written
}
