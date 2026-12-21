# Sourced only for the paired phone replay. All hooks target private build copies.
Copy-Item "$PSScriptRoot/fixed_compare.rs" "$Work/src/"
Add-Content "$Work/src/lib.rs" 'mod fixed_compare;'
$java="$Work/LiveMenu.java"
# Both sessions run on the same worker thread. Keep stop, surface and pause handling.
$wall=$CompareMode -eq 'live'
# A new checkpoint can still be on the black loading screen at frame 1650.
# Keep the historical replay length unchanged for exact tick comparisons.
$endFrame=if($wall){2375}else{1650}
if($wall){
    # Count actual callback activity. Do not add locks, timers or logging to the audio thread.
    $audioSource="$Work/live-audio.cpp"
    Copy-Item native/preview/audio.cpp $audioSource
    Set-ProbeHook $audioSource 'std::atomic<int> device{0};' 'std::atomic<int> device{0};
    std::atomic<unsigned> sinkFrames{0},busyFrames{0};'
    Set-ProbeHook $audioSource 'if(guard)self.mix(out,frames);' 'if(guard)self.mix(out,frames);
        else self.busyFrames.fetch_add(unsigned(frames),std::memory_order_relaxed);
        self.sinkFrames.fetch_add(unsigned(frames),std::memory_order_relaxed);'
    Set-ProbeHook $audioSource 'missing=%u errors=%u",m->device.load(),' 'missing=%u errors=%u sinkFrames=%u busyFrames=%u",m->device.load(),'
    Set-ProbeHook $audioSource 'm->miss,m->errors);' 'm->miss,m->errors,m->sinkFrames.load(),m->busyFrames.load());'
    Set-ProbeHook $screen 'let mut b=[0 as c_char;160];' 'let mut b=[0 as c_char;256];'
}else{
    $audioSource="$Work/offline-audio.cpp"
    $audio=[IO.File]::ReadAllText((Resolve-Path 'native/preview/audio.cpp'))
    if([regex]::Matches($audio,'#ifdef __ANDROID__').Count -ne 5){throw 'Unexpected audio sink layout'}
    [IO.File]::WriteAllText($audioSource,$audio.Replace('#ifdef __ANDROID__','#if 0 // offline replay sink'))
    Set-ProbeHook $java 'long entered=now,parkNs=0;' 'if(completed>=0)return 0L;long entered=now,parkNs=0;'
}
$run='result=runWindow(data.elf,data.bytes,surface,Preview.profile(this),mode.width,mode.height,true,TextureMenu.path(this));'
Set-ProbeHook $java $run ($run+'
                if(result!=null && result.contains("frames='+$endFrame+' ") && !input.stopped){
                    '+$run+'
                }
                System.out.println("RD_PAIR_END "+result);')
# Detach from persistent saves immediately after reading. Never commit a simulated session.
Set-ProbeHook "$Work/src/profile.rs" 'p.root=Some(dir);' 'p.root=None;'
Set-ProbeHook "$Work/src/profile.rs" 'pub fn flush(&mut self)->io::Result<()>{' 'pub fn replay_hash(&self)->Result<u32,String>{
        // encode appends a little-endian CRC. Hashing the trailer as well
        // would always give the same CRC residue for every valid save.
        let bytes=encode(self.seq,&self.files).map_err(|e|format!("replay profile: {e}"))?;
        Ok(crc(&bytes[..bytes.len()-4]))
    }
    pub fn flush(&mut self)->io::Result<()>{
        assert!(self.root.is_none());'
Set-ProbeHook "$Work/src/bridge.rs" 'for i in 0..emu.hle.thunks.len() as u32 {' 'for i in 0..emu.hle.thunks.len() as u32 {
            if !crate::fixed_compare::fast(){break}'
$enableClock=if($wall){''}else{'state.fixed.set(true);'}
Set-ProbeHook $screen 'let path=unsafe{preview_profile(ctx)};' ($enableClock+'crate::fixed_compare::begin();
    let path=unsafe{preview_profile(ctx)};')
Set-ProbeHook $screen 'let mut frame=0u32;' 'let mut frame=0u32;
    if saves.borrow().restored==0{return Err("replay requires a checkpoint".into())}
    let mut trace=crate::fixed_compare::Trace::new(saves.borrow().replay_hash()?,e.icount);'
Set-ProbeHook $screen 'let mut clock=0;' ('if frame=='+$endFrame+'{break}
            let mut clock=0;')
$assignClock=if($wall){''}else{'clock=frame*1000/60;'}
if(!$wall){
    Set-ProbeHook $screen 'if state.start.get().is_none(){state.start.set(Some(Instant::now()))}' '/* No wall clock in the replay. */'
}
Set-ProbeHook $screen 'e.native.as_mut().unwrap().begin_frame(e.icount);' ($assignClock+'
            packet=crate::fixed_compare::packet(frame);
            e.native.as_mut().unwrap().begin_frame(e.icount);')
Set-ProbeHook $screen 'let res=e.call(render,&[env,cls]);' 'let res=e.call(render,&[env,cls]);let render_end=e.icount;'
Set-ProbeHook $screen 'let Ok(op)=CString::new(n)' 'crate::fixed_compare::audio(n,id,arg);
                let Ok(op)=CString::new(n)'
Set-ProbeHook $screen 'let t4=Instant::now();' 'if let Some(record)=trace.record(frame,ticks,render_end,e.icount,e.hle.gl.calls as u64,
        state.polls.get(),state.extra.get(),state.read.get(),e.native.as_ref().unwrap().compare_count()){
        let text=CString::new(record).unwrap();unsafe{preview_status(ctx,text.as_ptr())};
    }
    let t4=Instant::now();'
Set-ProbeHook $screen 'Ok(format!("frames={frame} calls=' 'let metrics=format!("fixed={} elapsedMs={} touches={} {}",state.fixed.get(),state.start.get().map_or(0,|t|t.elapsed().as_millis()),touches,status());
    let end=trace.finish(frame,saves.borrow().replay_hash()?,metrics);
    let text=CString::new(end).unwrap();unsafe{preview_status(ctx,text.as_ptr())};
    Ok(format!("frames={frame} calls='
