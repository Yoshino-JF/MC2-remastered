#requires -Version 7.0
# Run after build-preview.ps1. Only instrument a private copy of the desktop sources.
param([switch]$SkipMovies,[switch]$PrisonDrop,[switch]$FixedRate,[switch]$LiveDraw,[string]$ProfileDir,
      [ValidateRange(0,128)][int]$ControlRepeats=0,[switch]$Warp,
      [ValidateRange(-1,8192)][int]$TraceDraw=-1,[switch]$SplitTriangles,
      [ValidateRange(128,4000000)][int]$SplitAbove=128,[switch]$Benchmark,[switch]$TraceCpu,
      [switch]$JitStudy,[switch]$WarmStudy,[ValidateRange(0,4000000)][int]$FlushAbove=0,[switch]$Shake4K,
      [switch]$Direct60,[ValidateSet('2560x1440','1991x1120','2436x1120','2400x1080')][string]$DirectSize='2436x1120',
      [switch]$ProbeDivide,[switch]$GlyphStudy,[switch]$GlyphReuse,[switch]$CompareProbe,[switch]$HudStudy,[switch]$HudLayout,
      [switch]$HudGestures,[switch]$HudBindings,
      [ValidateSet('prison','oil','corridor','all')][string]$BindingScene='all',[switch]$ResumeStudy)
if($HudBindings){$HudGestures=$true}
if($HudGestures){$HudLayout=$true}
if($HudLayout){$HudStudy=$true}
if($HudStudy -and (!$Direct60 -or $GlyphStudy -or $GlyphReuse -or $ProbeDivide -or $CompareProbe)){
    throw 'Use HudStudy separately with Direct60'
}
if($GlyphReuse){$GlyphStudy=$true}
if($CompareProbe -and (!$Direct60 -or $GlyphStudy -or $ProbeDivide)){throw 'Use CompareProbe separately with Direct60'}
if($GlyphStudy -and !$Direct60){throw 'GlyphStudy requires Direct60'}
if($ProbeDivide -and !$Direct60){throw 'ProbeDivide requires Direct60'}
if($Direct60){
    if(!$ProfileDir -or $LiveDraw -or $Shake4K -or $FixedRate -or $Benchmark -or $TraceCpu -or
       $JitStudy -or $WarmStudy -or $SplitTriangles -or $ControlRepeats -or $FlushAbove -or $Warp){
        throw 'Run Direct60 separately with an oilrig ProfileDir'
    }
    $FixedRate=$true # use the scripted clock, without draw capture
}
if($Shake4K){
    if(!$ProfileDir){throw 'Shake4K requires an oilrig ProfileDir'}
    $LiveDraw=$true
}
if($WarmStudy){
    if(!$ProfileDir -or $TraceCpu -or $JitStudy -or $Benchmark -or $ControlRepeats){
        throw 'Use WarmStudy separately with a desktop second mission profile'
    }
    $FixedRate=$true
}
if($JitStudy){
    if(!$ProfileDir){throw 'JitStudy requires the desktop oilrig profile'}
    $TraceCpu=$true
}
if($TraceCpu -and ($Benchmark -or $ControlRepeats)){throw 'TraceCpu is a separate timing run'}
if($Benchmark -or $TraceCpu){$FixedRate=$true}
if($PSBoundParameters.ContainsKey('SplitAbove')){$SplitTriangles=$true}
if($TraceDraw -ge 0 -and !$ControlRepeats){throw "TraceDraw requires ControlRepeats"}
if($ControlRepeats -or ($Warp -and !$LiveDraw) -or $SplitTriangles -or $FlushAbove){$FixedRate=$true}
if($LiveDraw){
    if($FixedRate){throw 'Run LiveDraw separately from desktop diagnostics'}
    $FixedRate=$true
}
if($FixedRate){$PrisonDrop=$true}
$ErrorActionPreference = 'Stop'
$oldPath = $env:PATH
$oldTemp, $oldTmp = $env:TEMP, $env:TMP
$dropVars='RD_RATE_TEST','RD_DROP_MODE','RD_DROP_DX','RD_TRACE_DROP','RD_TEST_PROFILE','RD_TEXTURE_PACK','RD_TEST_SIZE','RD_TEST_SCALE'
$prior=@{}
foreach($v in $dropVars){$prior[$v]=[Environment]::GetEnvironmentVariable($v)}
Push-Location "$PSScriptRoot/../.."
try {
    $base = 'out/rd-preview'
    $work = 'out/rd-crosslevel'
    if($ResumeStudy){
        if($PrisonDrop -or !$env:RD_TEST_PROFILE){throw 'ResumeStudy needs an isolated campaign profile'}
        $work=Join-Path (Split-Path $env:RD_TEST_PROFILE -Parent) 'crosslevel'
        if(Test-Path $work){throw 'Use a fresh resume test directory'}
    }
    if($PrisonDrop){$work='out/rd-drop-'+[guid]::NewGuid().ToString('N');Write-Host "Drop replay $work"}
    if ((Get-FileHash out/rd-lab/game.so).Hash -ne 'A3A29A431EDCB77400CB97C5024F2CC4773714279C47351C299E0A4249AB920C') {
        throw 'Guest build does not match the tested object layout'
    }
    $bin = "$pwd/.tools/llvm-mingw-20261215-ucrt-x86_64/bin"
    $angle = Get-ChildItem "$env:LOCALAPPDATA/Programs/Microsoft VS Code/*/libEGL.dll" |
        Where-Object { Test-Path "$($_.DirectoryName)/libGLESv2.dll" } |
        Sort-Object LastWriteTime -Descending | Select-Object -First 1 -ExpandProperty DirectoryName
    if (!$angle) { throw 'Missing ANGLE' }
    $env:PATH = "$bin;$angle;$oldPath"
    New-Item -ItemType Directory -Path $work -Force | Out-Null
    $env:TEMP = $env:TMP = (Resolve-Path $work).Path
    Copy-Item "$base/src" $work -Recurse -Force
    if($CompareProbe){Copy-Item native/rd/bridge.rs "$work/src/bridge.rs" -Force}
    Copy-Item "$base/ranges.tsv" $work -Force
    Copy-Item "$PSScriptRoot/transition.rs" "$work/src/" -Force
    if($PrisonDrop){Add-Content "$work/src/transition.rs" ("`n"+[IO.File]::ReadAllText("$PSScriptRoot/drop.rs"))}
    Add-Content "$work/src/lib.rs" 'mod transition;'
    $screen = (Resolve-Path "$work/src/screen.rs").Path
    $code = [IO.File]::ReadAllText($screen)
    $skip = $SkipMovies.IsPresent.ToString().ToLowerInvariant()
    foreach ($marker in 'let mut touches=0;', 'state.clock.set(clock);') {
        if ([regex]::Matches($code, [regex]::Escape($marker)).Count -ne 1) { throw "Check replay hook $marker" }
    }
    $type=if($PrisonDrop){'DropReplay'}else{'Transition'}
    $arg=if($PrisonDrop){'&mut clock,guard'}else{$skip}
    $code = $code.Replace('let mut touches=0;', "let mut touches=0; let mut check=crate::transition::${type}::default();")
    $hook="check.step(&mut e,frame,&mut packet,$arg)?;"
    if($ResumeStudy){
        $hook='if std::env::var_os("RD_RESUME_ONLY").is_none(){'+$hook+'}'
    }
    if($FixedRate){
        $hook='if std::env::var_os("RD_DROP_MODE").is_some(){'+$hook+'}'
    }
    if($HudGestures){
        Add-Content "$work/src/transition.rs" ("`n"+[IO.File]::ReadAllText("$PSScriptRoot/hud-corridor.rs"))
        $hook+='else if std::env::var_os("RD_HUD_CORRIDOR").is_some(){crate::transition::hud_corridor(&mut e,frame)?;}'
    }
    $code = $code.Replace('state.clock.set(clock);', "$hook state.clock.set(clock);")
    if($TraceCpu){
        # Time the private desktop bridge only. The timer itself affects execution,
        # so this run must stay separate from uninstrumented performance comparisons.
        $bridgePath="$pwd/$work/src/bridge.rs"
        $bridge=[IO.File]::ReadAllText($bridgePath)
        $call='let rc=unsafe{rd_run(raw,&mut s,budget.min(4096) as u32)};'
        $marker='if unsafe{preview_finish(ctx,frame)}'
        if(!$bridge.Contains($call) -or !$code.Contains($marker)){throw 'Unexpected CPU timing hooks'}
        $bridge=$bridge.Replace($call,'let t=Instant::now();'+$call+' crate::step_profile::add(t.elapsed().as_nanos() as u64);')
        [IO.File]::WriteAllText($bridgePath,$bridge)
        Copy-Item "$PSScriptRoot/step_profile.rs" "$work/src/" -Force
        Add-Content "$work/src/lib.rs" 'mod step_profile;'
        $code=$code.Replace($marker,'crate::step_profile::finish(frame); '+$marker)
    }
    [IO.File]::WriteAllText($screen, $code)
    $extraRust=@()
    if($CompareProbe){$extraRust=@('--cfg','rd_compare_probe')}
    if($ProbeDivide){$extraRust=@('--cfg','rd_divide_probe')}
    if($JitStudy){$extraRust=@('--cfg','rd_jit_study')}
    & .tools/rust/bin/rustc.exe @extraRust --edition=2021 --crate-name preview --crate-type=staticlib --target x86_64-pc-windows-gnu -C panic=abort -C opt-level=2 "$work/src/lib.rs" -o "$work/libpreview.a"
    if ($LASTEXITCODE) { throw "Rust build failed ($LASTEXITCODE)" }
    $libs = @('src/dynarmic/libdynarmic.a','externals/mcl/src/libmcl.a','externals/fmt/libfmt.a',
        'externals/zydis/libZydis.a','externals/zydis/zycore/libZycore.a') | ForEach-Object { "out/dyn-host/$_" }
    $opts = @('-std=c++20','-O3','-static','-Inative/rd',"-I$base/include")
    if($Direct60){$opts+='-DRD_DIRECT_TEST'}
    elseif($LiveDraw){$opts+='-DRD_LIVE_DRAW'}
    elseif($FixedRate){$opts+='-DRD_FIXED_DRAW'}
    $cpuObjects=@('out/dyn-host/rd.o')
    if($HudStudy){
        $opts+=@('-DRD_DRAW_STUDY','-DRD_HUD_STUDY')
        New-Item -ItemType File "$work/hud-study.flag"|Out-Null
        if($HudLayout){
            & "$bin/clang++.exe" -std=c++20 -O2 -static -Wall -Wextra -Werror tests/native/hud-layout.cpp -o "$work/hud-layout.exe"
            if($LASTEXITCODE){throw 'HUD layout unit build failed'}
            & "$work/hud-layout.exe"
            if($LASTEXITCODE){throw 'HUD layout unit test failed'}
        }
    }
    if($GlyphStudy -or $CompareProbe){
        if($GlyphStudy -and (Get-FileHash "$base/sample.bin").Hash -ne '1250B2EC0E146513DC1819B7A3E161425614D77D18C678182B44EE1B5AFF633F'){
            throw 'Glyph study requires the verified desktop resource pack'
        }
        if($GlyphStudy){
            py -B tests/native/glyph-identity.py
            if($LASTEXITCODE){throw 'Glyph study plan mismatch'}
            & "$bin/clang++.exe" -std=c++20 -O2 -static -Wall -Wextra -Werror tests/native/glyph-guard.cpp -o "$work/glyph-guard.exe"
            if($LASTEXITCODE){throw 'Glyph guard test build failed'}
            & "$work/glyph-guard.exe"
            if($LASTEXITCODE){throw 'Glyph guard regression failed'}
        }
        if($GlyphReuse){New-Item -ItemType File "$work/glyph-reuse.flag"|Out-Null}
        if($GlyphStudy){$opts+='-DRD_GLYPH_STUDY'}else{$opts+='-DRD_COMPARE_PROBE'}
        $rule=Select-String -Path out/dyn-host/build.ninja -Pattern '^build [^ ]*/a32_interface.cpp.obj:' -Context 0,4
        $includes=(($rule.Context.PostContext|Where-Object {$_ -match '^  INCLUDES ='}) -replace '^  INCLUDES = ','') -split ' '
        if(!$includes){throw 'Missing Dynarmic build options'}
        & "$bin/clang++.exe" @opts @includes -DNDEBUG -Itests/native -c native/rd/cpu.cpp -o "$work/probe.o"
        if($LASTEXITCODE){throw 'Probe CPU build failed'}
        $cpuObjects=@("$work/probe.o")
        if($CompareProbe){
            & "$bin/clang++.exe" @opts -Wall -Wextra -Werror tests/native/compare.cpp @cpuObjects @libs -o "$work/compare.exe"
            if($LASTEXITCODE){throw 'Compare regression build failed'}
            & "$work/compare.exe"
            if($LASTEXITCODE){throw 'Compare import regression failed'}
        }
    }
    if($WarmStudy){
        & ./native/rd/build-warm.ps1 -HostBuild
        $opts+=@('-DRD_WARM_TEST','-Iout/rd-warm/x64')
        $cpuObjects+='out/rd-warm/x64/interface.o'
    }
    if($JitStudy){
        & "$PSScriptRoot/build-jit-probe.ps1" -Work $work -Bin $bin
        $opts+='-DRD_TRACE_JIT'
        $cpuObjects=@("$work/cpu.o","$work/interface.o")
    }
    & "$bin/clang++.exe" @opts tests/native/frame.cpp native/preview/renderer.cpp native/preview/audio.cpp "$work/libpreview.a" @cpuObjects @libs "$base/libEGL.a" "$base/libGLESv2.a" -luser32 -lws2_32 -luserenv -lbcrypt -lntdll -ldbghelp -lsynchronization -o "$work/run.exe"
    if ($LASTEXITCODE) { throw "Link failed ($LASTEXITCODE)" }
    if($HudGestures){
        $seed=New-Item -ItemType Directory "$work/oil-baseline-direct-profile"
        foreach($n in 0..3){Copy-Item -LiteralPath "$ProfileDir/slot$n" -Destination $seed.FullName}
        if($HudBindings){
            & "$bin/clang++.exe" -std=c++20 -O2 -static -Wall -Wextra -Werror "-I$base/include" tests/native/hud-bindings.cpp "$base/libEGL.a" "$base/libGLESv2.a" -o "$work/hud-bindings.exe"
            if($LASTEXITCODE){throw 'HUD GL binding test build failed'}
            & "$work/hud-bindings.exe"
            if($LASTEXITCODE){throw 'HUD GL binding test failed'}
            $sceneArgs=@()
            if($BindingScene -ne 'all'){$sceneArgs=@('--scene',$BindingScene)}
            py -B tests/native/hud-bindings.py $work $DirectSize @sceneArgs
            if($LASTEXITCODE){throw "HUD binding replay failed, see $work"}
            return
        }
        py -B tests/native/hud-gestures.py $work $DirectSize --corridor
        if($LASTEXITCODE){throw "HUD gesture replay failed, see $work"}
        return
    }
    if($FixedRate){
        & "$bin/clang++.exe" @opts -Wall -Wextra -Werror tests/native/cadence.cpp -o "$work/cadence.exe"
        if($LASTEXITCODE){throw 'Cadence build failed'}
        & "$work/cadence.exe"
        if($LASTEXITCODE){throw 'Cadence test failed'}
        & "$bin/clang++.exe" @opts -Wall -Wextra -Werror tests/native/mesh-cache.cpp -o "$work/mesh-cache.exe"
        if($LASTEXITCODE){throw 'Mesh cache build failed'}
        & "$work/mesh-cache.exe"
        if($LASTEXITCODE){throw 'Mesh cache test failed'}
        $argsFixed=@("$work")
        if($Direct60){$argsFixed+=@('--direct60','--direct-size',$DirectSize)}
        if($LiveDraw){$argsFixed+='--live-draw'}
        if($Shake4K){$argsFixed+='--shake-4k'}
        if($ProfileDir){$argsFixed+=@('--profile',$ProfileDir)}
        if($ControlRepeats){$argsFixed+=@('--control-repeats',"$ControlRepeats")}
        if($Warp){$argsFixed+='--warp'}
        if($Benchmark){$argsFixed+='--benchmark'}
        if($WarmStudy){$argsFixed+='--warm-study'}
        if($JitStudy){$argsFixed+='--jit-study'}
        elseif($TraceCpu){$argsFixed+='--trace-cpu'}
        if($SplitTriangles){$argsFixed+=@('--split-above',"$SplitAbove")}
        if($FlushAbove){$argsFixed+=@('--flush-above',"$FlushAbove")}
        if($TraceDraw -ge 0){$argsFixed+=@('--trace-draw',"$TraceDraw")}
        py -B tests/native/fixed-rate.py @argsFixed
        if($LASTEXITCODE){throw "Fixed-rate test failed, see $work"}
        if($HudStudy){
            py -B tests/native/hud-study.py $work $DirectSize
            if($LASTEXITCODE){throw "HUD study failed, see $work"}
            if($HudLayout){
                py -B tests/native/hud-compare.py $work $DirectSize
                if($LASTEXITCODE){throw "HUD layout comparison failed, see $work"}
            }
        }
        return
    }
    if($PrisonDrop){
        $env:RD_TEST_SCALE='1';$env:RD_TEST_SIZE='800x480';$env:RD_TEXTURE_PACK=$null
        $env:RD_RATE_TEST='60';$env:RD_TRACE_DROP='1';$env:RD_DROP_DX='165'
        foreach($mode in '90','60','auto'){
            $env:RD_DROP_MODE=$mode
            $env:RD_TEST_PROFILE=(New-Item -ItemType Directory "$work/profile-$mode").FullName
            $log="$work/$mode.log"
            & "$work/run.exe" out/rd-lab/game.so "$base/sample.bin" 3505 "$work/$mode.bin" 155 2 *> $log
            if($LASTEXITCODE -or !(Select-String -Quiet -Path $log -Pattern "^DROP OK $mode ") -or
               !(Select-String -Quiet -Path $log -Pattern '^PASS GLES2 frames=3505 ') -or
               !(Select-String -Quiet -Path $log -Pattern '^DROP_GUARD ')){
                Get-Content $log -Tail 5
                throw "Prison drop replay failed in $mode, see $log"
            }
            (Select-String -Path $log -Pattern '^DROP OK ').Line
        }
        return
    }
    $log = "$work/skip-$skip.log"
    & "$work/run.exe" out/rd-lab/game.so "$base/sample.bin" 7900 "$work/skip-$skip.bin" 155 2 *> $log
    $rc = $LASTEXITCODE
    Get-Content $log -Tail 12
    if ($rc -ne 0 -or !(Select-String -Quiet -Path $log -Pattern "^TRANSITION OK skip=$skip steps=6") -or
        !(Select-String -Quiet -Path $log -Pattern '^PASS GLES2 frames=7900 ')) {
        throw "Transition replay failed ($rc), see $log"
    }
} finally {
    if($PrisonDrop){foreach($v in $dropVars){[Environment]::SetEnvironmentVariable($v,$prior[$v])}}
    $env:PATH = $oldPath
    $env:TEMP, $env:TMP = $oldTemp, $oldTmp
    Pop-Location
}
