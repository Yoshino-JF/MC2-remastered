# Test an existing private candidate build, never the installed game.
param([Parameter(Mandatory)][string]$Device,
      [Parameter(Mandatory)][ValidatePattern('^cache-lab-[a-f0-9]{32}$')][string]$Workspace,
      [Parameter(Mandatory)][ValidateSet('short','fallback')][string]$Mode,
      [Parameter(Mandatory)][string]$ProfileDir,[switch]$BoundaryOnly,
      [ValidateSet('off','control','reuse')][string]$FontRun='off',[switch]$Lifecycle,
      [ValidateSet('off','prison','oil')][string]$HudScene='off')
$ErrorActionPreference='Stop'
$PSNativeCommandUseErrorActionPreference=$true
Push-Location "$PSScriptRoot/../.."
try {
    . ./env.ps1
    if($HudScene -ne 'off' -and ($Mode -ne 'short' -or $BoundaryOnly -or $Lifecycle -or $FontRun -ne 'off')){
        throw 'HUD replay needs the standalone short candidate'
    }
    if($Lifecycle -and ($FontRun -ne 'off' -or $BoundaryOnly)){throw 'Use Lifecycle alone'}
    $work="out/$Workspace"
    $apk="out/MC2-Runner-v0.8.1-$Mode.apk"
    if((Get-FileHash "$work/runner.apk").Hash -ne (Get-FileHash $apk).Hash){throw 'Candidate and workspace differ'}
    $out=(New-Item -ItemType Directory ("out/compare-live-"+[guid]::NewGuid().ToString('N'))).FullName
    Write-Host "Output $out"
    $cpu="$work/lib/arm64-v8a/libretro_cpu.so"
    $label=$Mode
    if($FontRun -ne 'off'){
        if($Mode -ne 'fallback' -or $BoundaryOnly){throw 'Use an unmodified fallback archive for font experiments'}
        $label="font-$FontRun"
        if($FontRun -eq 'reuse'){
            & ./native/rd/build-warm.ps1 -GlyphProbe -GlyphBench (Split-Path $out -Leaf)
            $cpu="$out/glyph-cpu/libretro_cpu.so"
        }
    }
    if($BoundaryOnly){
        if($Mode -ne 'fallback'){throw 'BoundaryOnly requires the unoptimized Rust archive'}
        & ./native/rd/build-warm.ps1 -CandidateWork $Workspace -BoundaryOnly
        $cpu="$work/cpu-boundary/libretro_cpu.so"
        $label='boundary'
    }
    $symbols=& "$llvm/llvm-nm.exe" -D --defined-only $cpu
    if(($symbols -match 'rd_compare_count') -or [bool]($symbols -match ' rd_bind_compare$') -ne ($Mode -eq 'short')){throw 'Wrong CPU mode'}
    # Disable the device sink only in the standalone executable. The mixer
    # advances from the same simulated timestamps as the game.
    $audio=Get-Content native/preview/audio.cpp -Raw
    if([regex]::Matches($audio,'#ifdef __ANDROID__').Count -ne 5){throw 'Unexpected mixer layout'}
    $driver='tests/native/candidate-bench.cpp'
    if($Lifecycle){
        $label="lifecycle-$Mode"
        $driver='tests/native/candidate-lifecycle.cpp'
        $marker='return AAUDIO_CALLBACK_RESULT_CONTINUE;'
        if($audio.Split($marker).Length -ne 2){throw 'Check callback layout'}
        $audio='extern "C" void lifecycle_callback();'+"`n"+$audio.Replace($marker,'std::fill_n(out,frames*2,0.f);lifecycle_callback();'+$marker)
    }else{$audio=$audio.Replace('#ifdef __ANDROID__','#if 0 // offline benchmark')}
    [IO.File]::WriteAllText("$out/audio.cpp",$audio)
    $opts=@('--target=aarch64-linux-android29','-std=c++20','-O3','-static-libstdc++','-Wl,-z,max-page-size=16384',
      '-Wl,--no-undefined','-Inative/rd','-Inative/preview')
    if($FontRun -ne 'off'){$opts+='-DRD_FONT_BENCH'}
    if($HudScene -ne 'off'){
        $opts+=@('-DRD_HUD_CONTROLS','-DRD_HUD_PROBE')
        if($HudScene -eq 'oil'){$opts+='-DRD_HUD_OIL'}
        $label="hud-$HudScene-$Mode"
        $driver='tests/native/candidate-hud.cpp'
    }
    if($Lifecycle){$opts+=@('-Wl,--wrap=rd_preview','-Wl,--wrap=AAudioStream_requestStart','-Wl,--wrap=AAudioStream_close','-laaudio')}
    & "$llvm/clang++.exe" @opts $driver native/preview/renderer.cpp "$out/audio.cpp" "$work/arm-lab.a" $cpu -llog -ldl -lm -lEGL -lGLESv2 -landroid -o "$out/run"
    Copy-Item $cpu "$out/libretro_cpu.so"
    Set-Content "$out/mode.txt" "$label $Workspace $((Get-FileHash $apk).Hash)"
    & py -B tests/native/live-compare-device.py $Device $out $ProfileDir
    Get-Content "$out/live.log" | Select-String '^RD_CANDIDATE |^RD_TIMES |^RD_LIFE |^PASS lifecycle|^RD_HUD |^PASS HUD' | ForEach-Object Line
}finally{Pop-Location}

