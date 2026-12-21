#requires -Version 7.0
# Two processes, no WebView/phone saves. Run after build-preview.ps1.
param([switch]$SkipMovies,[ValidateSet(1,2)][int]$Scale=2,[ValidateSet('1920x1080','2436x1120','3840x2160')][string]$Size)
$ErrorActionPreference='Stop'
$previous=@($env:PATH,$env:RD_TRACE_AUDIO,$env:RD_TEST_PROFILE,$env:TEMP,$env:TMP,$env:RD_TEST_SCALE)
$previousSize=$env:RD_TEST_SIZE
$priorRate,$priorResume=$env:RD_RATE_TEST,$env:RD_RESUME_ONLY
Push-Location "$PSScriptRoot/../.."
try {
    $bin="$pwd/.tools/llvm-mingw-20261215-ucrt-x86_64"
    $base="$pwd/out/rd-preview"
    $angle=Get-ChildItem "$env:LOCALAPPDATA/Programs/Microsoft VS Code/*/libEGL.dll" |
        Where-Object {Test-Path "$($_.DirectoryName)/libGLESv2.dll"} |
        Sort-Object LastWriteTime -Descending | Select-Object -First 1 -ExpandProperty DirectoryName
    if(!$angle){throw 'Missing ANGLE'}
    $env:PATH="$bin/bin;$angle;$env:PATH"
    $qa=(New-Item -ItemType Directory -Path ("out/rd-resume-"+[guid]::NewGuid().ToString("N"))).FullName
    Write-Host "Isolated test data $qa"
    $env:TEMP=$env:TMP=$qa
    # LLVM MinGW ships compiler-rt and libunwind under different names from rustc's GCC defaults.
    Copy-Item "$bin/lib/clang/23/lib/windows/libclang_rt.builtins-x86_64.a" "$qa/libgcc.a"
    Copy-Item "$bin/x86_64-w64-mingw32/lib/libunwind.a" "$qa/libgcc_eh.a"
    & .tools/rust/bin/rustc.exe -L "native=$qa" --edition=2021 --test --target x86_64-pc-windows-gnu native/preview/profile.rs -o "$qa/profile.exe"
    if($LASTEXITCODE){throw "profile test build $LASTEXITCODE"}
    & "$qa/profile.exe"
    if($LASTEXITCODE){throw "profile test $LASTEXITCODE"}
    & "$bin/bin/clang++.exe" -std=c++20 -O2 -static tests/native/audio.cpp -o "$qa/audio.exe"
    if($LASTEXITCODE){throw "audio test build $LASTEXITCODE"}
    & "$qa/audio.exe"
    if($LASTEXITCODE){throw "audio test $LASTEXITCODE"}
    $env:RD_TEST_PROFILE="$qa/profile"
    $env:RD_TEST_SCALE="$Scale"
    $env:RD_TEST_SIZE=$Size
    $w=800*$Scale;$h=480*$Scale
    if($Size){$w,$h=$Size.Split('x') | ForEach-Object {[int]$_}}
    $env:RD_TRACE_AUDIO='1'
    $env:RD_RATE_TEST=$env:RD_RESUME_ONLY=$null
    & "$PSScriptRoot/transition.ps1" -SkipMovies:$SkipMovies -ResumeStudy
    Copy-Item ("$qa/crosslevel/skip-"+$SkipMovies.IsPresent.ToString().ToLowerInvariant()+".log") "$qa/first.log"
    # Same freshly built renderer, new process, no checkpoint jumps on reload.
    $env:RD_RESUME_ONLY='1'
    & "$qa/crosslevel/run.exe" out/rd-lab/game.so "$base/sample.bin" 3400 "$qa/resumed.bin" 155 4 *> "$qa/resumed.log"
    $rc=$LASTEXITCODE
    Get-Content "$qa/resumed.log" -Tail 5
    if($rc){throw "Resume process failed ($rc)"}
    if((Get-Item "$qa/resumed.bin").Length -ne ($w*$h*4)){throw 'Incorrect resume framebuffer dimensions'}
    Write-Host "PASS resume readback ${w}x${h}"
    $first=Get-Content "$qa/first.log"
    $second=Get-Content "$qa/resumed.log"
    foreach($key in 'app/SaveGame.bin','app/CheckPoint.bin'){
        $save=@($first | Where-Object { $_.StartsWith("SAVE $key ") })[-1]
        if(!$save -or $second -notcontains $save.Replace('SAVE ','LOAD ')){throw "Did not reopen matching $key"}
        Write-Host "Verified $save"
    }
    foreach($pattern in '^PASS GLES2 frames=3400 ','^SESSION save=[1-9]\d* reads=[1-9]\d* .*decoded=[1-9]\d* .*pcm=[1-9]\d* missing=0 errors=0$',
        'loadMusic \d+ mus_oilrig_idle\.ogg bytes=[1-9]','playSound \d+ cin_M2_ocean\.ogg bytes=[1-9]',
        'playSound \d+ CIN_L02_.*LEWIS.*\.ogg bytes=[1-9]','playSound \d+ lvl_M16_reload\.ogg bytes=[1-9]'){
        if(!($second -match $pattern)){throw "Missing resume evidence $pattern"}
    }
    if($second -match 'mus_prison_'){throw "Prison music after resuming oilrig"}
    Write-Host "PASS cold resume into oilrig, matching checkpoint and campaign, music, ocean, speech and reload"
}finally{
    $env:PATH,$env:RD_TRACE_AUDIO,$env:RD_TEST_PROFILE,$env:TEMP,$env:TMP,$env:RD_TEST_SCALE=$previous
    $env:RD_TEST_SIZE=$previousSize
    $env:RD_RATE_TEST,$env:RD_RESUME_ONLY=$priorRate,$priorResume
    Pop-Location
}
