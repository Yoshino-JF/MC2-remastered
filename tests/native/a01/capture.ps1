#requires -Version 7.0
# Desktop only. Run after build-preview.ps1. Never touch the source save.
param([Parameter(Mandatory)][string]$ProfileDir,[ValidateSet(60,90)][int]$Hz=60)
$ErrorActionPreference='Stop'
$PSNativeCommandUseErrorActionPreference=$true
$seed=(Resolve-Path -LiteralPath $ProfileDir).Path
$vars='PATH','TEMP','TMP','RD_TEST_PROFILE','RD_RATE_TEST','RD_TEST_SIZE','RD_TEST_SCALE','RD_TEXTURE_PACK','RD_DRAW_FRAMES','RD_TRACE_AUDIO'
$prior=@{}
foreach($key in $vars){$prior[$key]=[Environment]::GetEnvironmentVariable($key)}
Push-Location "$PSScriptRoot/../../.."
try {
    $qa=(New-Item -ItemType Directory -Path ('out/uv-a01-'+[guid]::NewGuid().ToString('N'))).FullName
    Write-Host "Audit $qa"
    $env:TEMP=$env:TMP=$qa
    $bin="$pwd/.tools/llvm-mingw-20261215-ucrt-x86_64/bin"
    $angle=Get-ChildItem "$env:LOCALAPPDATA/Programs/Microsoft VS Code/*/libEGL.dll" |
        Where-Object {Test-Path "$($_.DirectoryName)/libGLESv2.dll"} |
        Sort-Object LastWriteTime -Descending | Select-Object -First 1 -ExpandProperty DirectoryName
    if(!$angle){throw 'Missing ANGLE'}
    $env:PATH="$bin;$angle;$env:PATH"
    $lab='out/rd-preview'
    $src='.tools/reference/dynarmic'
    $libs='src/dynarmic/libdynarmic.a','externals/mcl/src/libmcl.a','externals/fmt/libfmt.a','externals/zydis/libZydis.a','externals/zydis/zycore/libZycore.a'
    $hostLibs=$libs | ForEach-Object {"out/dyn-host/$_"}
    $opts=@('-std=c++20','-O3',"-I$src/src","-I$src/externals/mcl/include",'-Inative/rd',"-I$lab/include",'-static')
    & "$bin/clang++.exe" @opts tests/native/draw-coverage.cpp -o "$qa/coverage.exe"
    & "$qa/coverage.exe"
    & "$bin/clang++.exe" @opts -DRD_DRAW_STUDY -DRD_UV_AUDIT tests/native/frame.cpp native/preview/renderer.cpp native/preview/audio.cpp "$lab/libpreview.a" out/dyn-host/rd.o @hostLibs "$lab/libEGL.a" "$lab/libGLESv2.a" -luser32 -lws2_32 -luserenv -lbcrypt -lntdll -ldbghelp -lsynchronization -o "$qa/audit.exe"
    $env:RD_TEST_SCALE='1'
    $env:RD_TRACE_AUDIO='1'
    $env:RD_TEST_SIZE='800x480'
    $env:RD_RATE_TEST="$Hz"
    Remove-Item Env:RD_TEXTURE_PACK -ErrorAction SilentlyContinue
    foreach($scene in 'prison','oilrig'){
        $env:RD_TEST_PROFILE=(New-Item -ItemType Directory -Path "$qa/$scene-profile").FullName
        if($scene -eq 'prison'){
            $frames=1570,1730,2050,2150,2375,2450,2490,2560
            $case=2
        }else{
            $frames=2550,2760,3028,3384,3600,3900,4020,4160,4200,4320
            $case=4
            Copy-Item "$seed/slot[0-3]" $env:RD_TEST_PROFILE
        }
        $env:RD_DRAW_FRAMES=($frames | ForEach-Object {[math]::Floor($_*$Hz/60)}) -join ','
        & "$qa/audit.exe" out/rd-lab/game.so "$lab/sample.bin" $frames[-1] "$qa/$scene.bin" 155 $case *> "$qa/$scene.log"
        $lines=Get-Content "$qa/$scene.log"
        $end=$frames[-1]*$Hz/60
        if(!($lines -match "^PASS GLES2 frames=$end ") -or !($lines -match ' uvMask=')){throw "Incomplete $scene capture"}
        $lines | Where-Object {$_ -match '^PASS GLES2'}
    }
} finally {
    foreach($key in $vars){[Environment]::SetEnvironmentVariable($key,$prior[$key])}
    Pop-Location
}
