"""Third, independent ARMv7 reference. No game data checked in."""
import sys
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parents[2]/'.tools/arm-test'))
from unicorn import Uc, UC_ARCH_ARM, UC_MODE_THUMB
from unicorn import arm_const as arm

def replay(line):
    parts=line.split()
    k,blocks,ops,n=map(int,parts[1:5])
    assert parts[0]=='RD1' and len(parts)==169+3*n
    start=[int(x,16) for x in parts[5:87]]
    end=[int(x,16) for x in parts[87:169]]
    m=Uc(UC_ARCH_ARM,UC_MODE_THUMB)
    regs=[getattr(arm,'UC_ARM_REG_R'+str(i)) for i in range(16)]
    regs+=[getattr(arm,'UC_ARM_REG_D'+str(i)) for i in range(32)]
    regs+=[arm.UC_ARM_REG_CPSR,arm.UC_ARM_REG_FPSCR]
    def pack(s):
        return s[:16]+[s[i]|(s[i+1]<<32) for i in range(16,80,2)]+s[80:]
    chunks=[(int(parts[i],16),bytes.fromhex(parts[i+1]),bytes.fromhex(parts[i+2])) for i in range(169,len(parts),3)]
    for p in {a & ~4095 for a,_,_ in chunks}|{end[15]&~4095}:
        m.mem_map(p,4096)
    for a,b,_ in chunks:
        m.mem_write(a,b)
    m.reg_write(arm.UC_ARM_REG_FPEXC,1<<30)
    m.reg_write(arm.UC_ARM_REG_CPSR,start[80]) # Select the user register bank before setting SP/LR.
    for r,v in zip(regs,pack(start)):
        m.reg_write(r,v)
    m.emu_start(start[15]|1,end[15],count=ops*4+64)
    diff=[(i,m.reg_read(r),v) for i,(r,v) in enumerate(zip(regs,pack(end))) if m.reg_read(r)!=v]
    if any(m.mem_read(a,32)!=b for a,_,b in chunks):
        raise ValueError('memory mismatch')
    return k,diff

if __name__=='__main__':
    output=[]
    for i,line in enumerate(Path(sys.argv[1]).read_text().splitlines()):
        k,d=replay(line)
        if d:
            if len(d)!=1 or d[0][0]!=49 or (d[0][1]^d[0][2])!=16 or not (d[0][1]&16):
                raise ValueError(f'unexpected ARM difference in case {i}: {d}')
            parts=line.split()
            parts[168]=f'{d[0][1]:08x}'
            line=' '.join(parts)
            print(f'case {i}: ARM FPSCR.IXC set, interpreter clear')
        output.append(line)
    if not output or Path(sys.argv[1]).resolve()==Path(sys.argv[2]).resolve():
        raise ValueError('expected nonempty input and separate oracle file')
    Path(sys.argv[2]).write_text('\n'.join(output)+'\n',encoding='ascii')
