"""Compare the Android translator's generated code with real ARM/Thumb instructions.
Only synthetic arithmetic blocks run in the emulator. No game archives or device needed.
"""
import random
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / '.tools' / 'arm-test'))
from unicorn import Uc, UC_ARCH_ARM, UC_ARCH_ARM64, UC_MODE_ARM, UC_MODE_THUMB
from unicorn import arm_const as a32, arm64_const as a64

BASE, IN, OUT, REGS, STOP = 0x100000, 0x140000, 0x141000, 0x142000, 0x143000
host = Uc(UC_ARCH_ARM64, UC_MODE_ARM)
host.mem_map(BASE, 0x50000)
image = Path(sys.argv[1]).read_bytes()
entry = BASE + int(sys.argv[2], 16)
assert image[:6] == b'\x7fELF\x02\x01' and struct.unpack_from('<H', image, 18)[0] == 183
phoff, = struct.unpack_from('<Q', image, 32)
stride, count = struct.unpack_from('<HH', image, 54)
for i in range(count):
    kind, flags, off, va, _, size, _, align = struct.unpack_from('<II6Q', image, phoff + i * stride)
    if kind == 1:
        assert align >= 16384 and va + size < IN - BASE
        host.mem_write(BASE + va, image[off:off + size])

def call(address, *args):
    for i, arg in enumerate(args):
        host.reg_write(getattr(a64, 'UC_ARM64_REG_X' + str(i)), arg)
    host.reg_write(a64.UC_ARM64_REG_SP, BASE + 0x4fff0)
    host.reg_write(a64.UC_ARM64_REG_LR, STOP)
    host.emu_start(address, STOP, count=30000)
    assert host.reg_read(a64.UC_ARM64_REG_PC) == STOP
    return host.reg_read(a64.UC_ARM64_REG_X0)

def compile_block(words, thumb, capacity=193):
    code = struct.pack('<%dI' % len(words), *words)
    host.mem_write(IN, code)
    host.mem_write(OUT, b'\xcc' * 776)
    n = call(entry, IN, len(words), thumb, OUT, capacity)
    assert n <= capacity and host.mem_read(OUT + 4*n, 4) == b'\xcc' * 4
    if not n:
        assert host.mem_read(OUT, 776) == b'\xcc' * 776
    return n

rng = random.Random(0x4d4332)
def encode(t, src, dst, imm, sub):
    if t:
        return (0xf1a0 if sub else 0xf100) | src | (dst << 24) | (imm << 16)
    return (0xe2400000 if sub else 0xe2800000) | (src << 16) | (dst << 12) | imm

def compare(t, words):
    n = compile_block(words, t)
    assert 0 < n <= 3 * len(words) + 1
    original = Uc(UC_ARCH_ARM, UC_MODE_THUMB if t else UC_MODE_ARM)
    original.mem_map(IN, 4096)
    original.mem_write(IN, bytes(host.mem_read(IN, len(words)*4)))
    values = [0, 0xffffffff, 0x80000000, 0x7fffffff] + [rng.getrandbits(32) for _ in range(9)]
    ids = [getattr(a32, 'UC_ARM_REG_R' + str(i)) for i in range(13)]
    for reg, value in zip(ids, values):
        original.reg_write(reg, value)
    flags = rng.getrandbits(4) << 28
    original.reg_write(a32.UC_ARM_REG_CPSR, (original.reg_read(a32.UC_ARM_REG_CPSR) & 0x0fffffff) | flags)
    original.emu_start(IN + t, IN + len(words)*4, count=len(words))
    assert original.reg_read(a32.UC_ARM_REG_PC) == IN + 4*len(words)
    expected = tuple(original.reg_read(reg) for reg in ids)
    host.mem_write(REGS, struct.pack('<13I', *values) + b'\xab' * 12)
    host.reg_write(a64.UC_ARM64_REG_NZCV, flags)
    host.ctl_remove_cache(OUT, OUT + 776)
    call(OUT, REGS)
    assert struct.unpack('<13I', host.mem_read(REGS, 52)) == expected, (t, words)
    assert host.mem_read(REGS + 52, 12) == b'\xab' * 12
    assert host.reg_read(a64.UC_ARM64_REG_NZCV) == flags == original.reg_read(a32.UC_ARM_REG_CPSR) & 0xf0000000
    return n

for t in (0, 1):
    assert compare(t, [encode(t, 1, 0, 1, False), encode(t, 0, 0, 2, False)]) == 4
    assert compare(t, [encode(t, 0, 0, 255, True)] * 64) == 13
    for _ in range(128):
        compare(t, [encode(t, rng.randrange(13), rng.randrange(13), rng.randrange(256), rng.randrange(2))
                    for _ in range(rng.randint(1, 64))])
    valid = encode(t, 0, 0, 1, False)
    for invalid in ([0xf110, 0x1000f100, 0xf10d, 0x0f00f100, 0xbf00] if t else
                    [0x12800001, 0xe2900001, 0xe2800101, 0xe28d0001, 0xe280f001, 0xea000000]):
        assert compile_block([valid, invalid], t) == 0
    assert compile_block([], t) == compile_block([valid]*65, t) == compile_block([valid], t, 3) == 0
assert compile_block([0xe2800001], 2) == 0
print('PASS Android ARM64 translator in emulation: 260 ARM/Thumb-2 blocks, 18 rejected inputs, registers and NZCV matched')
