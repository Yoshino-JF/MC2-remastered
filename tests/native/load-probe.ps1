# Opt-in diagnostic APK. Build from a private copy, never replace release sources or .so.
param([Parameter(Mandatory)][string]$Work,[switch]$ProbeDivide,[ValidateSet('off','control','fast','replay','live')][string]$CompareMode='off')
$ErrorActionPreference='Stop'
$PSNativeCommandUseErrorActionPreference=$true
function Set-ProbeHook([string]$File,[string]$Anchor,[string]$Replacement){
    $s=[IO.File]::ReadAllText($File)
    if([regex]::Matches($s,[regex]::Escape($Anchor)).Count -ne 1){throw "Check timing hook: $Anchor"}
    [IO.File]::WriteAllText($File,$s.Replace($Anchor,$Replacement))
}
Copy-Item out/rd-preview/src $Work -Recurse
Copy-Item out/rd-preview/ranges.tsv "$Work/ranges.tsv"
Copy-Item "$PSScriptRoot/load_probe.rs" "$Work/src/"
Add-Content "$Work/src/lib.rs" 'mod load_probe;'
Copy-Item native/preview/LiveMenu.java $Work
Set-ProbeHook "$Work/LiveMenu.java" 'session=value;' 'if(value.startsWith("RD_LOAD "))System.out.println(value);else session=value;'
$screen="$Work/src/screen.rs"
$cpu='let rc=unsafe{rd_run(raw,&mut s,budget.min(4096) as u32)};'
if($CompareMode -ne 'off'){
    # A timer on every crossing would bias the control by millions of clock reads.
    Copy-Item native/rd/bridge.rs "$Work/src/bridge.rs" -Force
    Set-ProbeHook "$Work/src/bridge.rs" $cpu ($cpu+'crate::load_probe::exit();')
    $cmp='fn cmp_bytes(mem: &Memory, a: u32, b: u32, n: usize, fold: bool) -> i32 {'
    Set-ProbeHook "$Work/src/hle/libc.rs" $cmp ($cmp+'
        crate::load_probe::compare(|| cmp_original(mem,a,b,n,fold))
    }
    '+$cmp.Replace('cmp_bytes','cmp_original'))
}else{
    Set-ProbeHook "$Work/src/bridge.rs" $cpu ('let probe=Instant::now();'+$cpu+'crate::load_probe::cpu(probe,s.r[15],s.r[14],rc);')
}
Set-ProbeHook $screen 'let p=off as usize;' 'let started=Instant::now();let p=off as usize;'
Set-ProbeHook $screen 'return dst.len()' 'crate::load_probe::file(started,dst.len());return dst.len()'
$call='unsafe{preview_gl(self.ctx,name.as_ptr(),name.len(),m.slice_mut(0,GUEST_SIZE).as_mut_ptr(),args.as_ptr())}'
Set-ProbeHook $screen $call ('let started=Instant::now();let value='+$call+';crate::load_probe::gl(started,name);value')
$call='let res=e.call(render,&[env,cls]);'
Set-ProbeHook $screen $call ('crate::load_probe::reset();let t0=Instant::now();let ticks=e.icount;'+$call+'let t1=Instant::now();')
$call='hle::thread::run_background(&mut e,2_000_000)?;'
Set-ProbeHook $screen $call ($call+'let t2=Instant::now();')
$call='saves.borrow_mut().flush().map_err(|e|format!("save commit: {e}"))?;'
Set-ProbeHook $screen $call ($call+'let t3=Instant::now();')
$call='if unsafe{preview_finish(ctx,frame)}!=0{return Err(format!("GL frame {frame}"))}'
Set-ProbeHook $screen $call ('let t4=Instant::now();'+$call+'
    if let Some(line)=crate::load_probe::summary(frame,e.icount-ticks,[t0,t1,t2,t3,t4,Instant::now()]){
        let line=if t4.duration_since(t0).as_millis()>=35 {line+&crate::load_probe::hotspots(&e)} else {line};
        let text=CString::new(line).unwrap();unsafe{preview_status(ctx,text.as_ptr())};
    }')
$extra=if($ProbeDivide){@('--cfg','rd_divide_probe')}else{@()}
$linkCpu='-Lout/dynarmic-arm64'
if($CompareMode -ne 'off'){
    $extra=@('--cfg','rd_compare_timing')
    Set-ProbeHook $screen 'crate::load_probe::reset();' 'crate::load_probe::reset();crate::load_probe::begin_compare(&e);'
    Set-ProbeHook $screen 'let line=if t4.duration_since(t0).as_millis()>=35' 'let line=line+&crate::load_probe::comparison(&e);let line=if t4.duration_since(t0).as_millis()>=35'
}
if($CompareMode -in 'fast','replay','live'){
    $extra+=@('--cfg','rd_compare_probe')
    & ./native/rd/build-warm.ps1 -CompareProbe
    $linkCpu='-Lout/rd-warm/arm64-compare'
}
$audioSource='native/preview/audio.cpp'
if($CompareMode -in 'replay','live'){
    . "$PSScriptRoot/fixed-compare.ps1"
}
& .tools/rust/bin/rustc.exe @extra --edition=2021 --crate-name lab --crate-type=staticlib --target aarch64-linux-android -C panic=abort -C opt-level=2 "$Work/src/lib.rs" -o "$Work/probe.a"
$arm=@('--target=aarch64-linux-android29','-Wl,-z,max-page-size=16384','-Wl,--exclude-libs,ALL','-Wl,--no-undefined','-static-libstdc++')
& "$llvm/clang++.exe" @arm -std=c++20 -O3 -Inative/rd -Inative/preview -fvisibility=hidden -fPIC -shared '-Wl,-soname,libretro_preview.so' native/preview/jni.cpp native/preview/renderer.cpp $audioSource -laaudio "$Work/probe.a" $linkCpu -lretro_cpu -llog -ldl -lm -lEGL -lGLESv2 -landroid -o "$Work/libretro_preview.so"
& "$llvm/llvm-strip.exe" --strip-unneeded "$Work/libretro_preview.so"
