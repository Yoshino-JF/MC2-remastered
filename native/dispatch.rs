let hot = &blk.hot;
        if hot.id == 0 {
            return self.exec_range(mem, &blk.insts, blk.arm, blk.end);
        }
        let start = hot.start as usize;
        let end = hot.end as usize;
        let pcoff = if blk.arm { 8 } else { 4 };
        for d in &blk.insts[..start] {
            if d.cond != COND_AL && !self.cond(d.cond) { continue; }
            self.r[15] = d.pc.wrapping_add(pcoff);
            if let Some(next) = self.exec(mem, d, blk.arm) { return next; }
        }
        #[cfg(check_hot)]
        let mut reference = self.clone();
        if !hot.run(self, mem) {
            return self.exec_range(mem, &blk.insts[start..], blk.arm, blk.end);
        }
        self.r[15] = blk.insts[end-1].pc.wrapping_add(pcoff);
        #[cfg(check_hot)]
        {
            reference.exec_range(mem, &blk.insts[start..end], blk.arm, blk.end);
            assert_eq!(self.r, reference.r, "translated register mismatch");
            assert_eq!(self.s, reference.s, "translated VFP mismatch");
            // Only a guaranteed, immediate NZCV overwrite may hide a flag change.
            if !blk.insts.get(end).is_some_and(hot::overwrites_flags) {
                assert_eq!((self.n,self.z,self.c,self.v),(reference.n,reference.z,reference.c,reference.v));
            }
        }
        self.exec_range(mem, &blk.insts[end..], blk.arm, blk.end)
    }

    fn exec_range(&mut self, mem:&mut Memory, code:&[Decoded], arm:bool, end:u32) -> u32 {
        let pcoff = if arm { 8 } else { 4 };
        for d in code {
