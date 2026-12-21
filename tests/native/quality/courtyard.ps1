#requires -Version 7.0
# Direct desktop replay only. One checkpoint and two private copies.
param([string]$Root='out/rd-corridor-1797736740980',[switch]$DiagnosticOnly)
$ErrorActionPreference='Stop'
$PSNativeCommandUseErrorActionPreference=$true
Push-Location "$PSScriptRoot/../../.."
$prior=@{}
foreach($v in Get-ChildItem Env:RD_*){$prior[$v.Name]=$v.Value}
$old=@($env:TEMP,$env:TMP,$env:PATH)
try{
    foreach($key in $prior.Keys){[Environment]::SetEnvironmentVariable($key,$null)}
    $seed=(Resolve-Path "$Root/arcade-profile").Path
    $paths=0..3 | ForEach-Object {"$seed/slot$_"}
    $hashes=(Get-FileHash -LiteralPath $paths).Hash
    $d=(New-Item -ItemType Directory -Path ('out/quality-court-'+[guid]::NewGuid().ToString('N'))).FullName
    Write-Output $d
    $env:TEMP=$env:TMP=$d
    $bin="$pwd/.tools/llvm-mingw-20261215-ucrt-x86_64/bin"
    $angle=Get-ChildItem "$env:LOCALAPPDATA/Programs/Microsoft VS Code/*/libEGL.dll" |
        Where-Object {Test-Path "$($_.DirectoryName)/libGLESv2.dll"} |
        Sort-Object LastWriteTime -Descending | Select-Object -First 1 -ExpandProperty DirectoryName
    if(!$angle){throw 'Missing ANGLE'}
    $env:PATH="$bin;$angle;$env:PATH"
    $base='out/rd-preview'
    $libs=@('src/dynarmic/libdynarmic.a','externals/mcl/src/libmcl.a','externals/fmt/libfmt.a','externals/zydis/libZydis.a','externals/zydis/zycore/libZycore.a') | ForEach-Object {"out/dyn-host/$_"}
    Get-FileHash -LiteralPath ($paths+@('out/rd-lab/game.so',"$base/sample.bin","$base/libpreview.a",'tests/native/frame.cpp','native/preview/renderer.cpp',"$Root/seal/step-2030.bin")) |
        Select-Object Path,Hash | ConvertTo-Json | Set-Content "$d/inputs.json"
    $env:RD_COURT_SHADER="$d/edge.frag"
    & "$PSScriptRoot/assemble-shader.ps1" -Effects | Set-Content $env:RD_COURT_SHADER
    (Get-Content tests/native/postfx/probe.h -Raw).Replace('struct PostStudy : PostCapture {','struct PostStudy : PostCapture { GLuint screen=0;') |
        Set-Content "$d/court-probe.h"
    (Get-Content "$PSScriptRoot/sequence.h" -Raw).Replace('frame>=3751&&frame<=4370','frame>=1951&&frame<=2030') |
        Set-Content "$d/court-sequence.h"
    $source=Get-Content native/preview/renderer.cpp -Raw
    function Set-CourtHook([string]$key,[string]$replacement){
        if($script:source.Split($key,[StringSplitOptions]::None).Length -ne 2){throw "Source changed $key"}
        $script:source=$script:source.Replace($key,$replacement)
    }
    Set-CourtHook '#include "texture_pack.h"' ('#include "texture_pack.h"'+[Environment]::NewLine+'#include "color_lut.h"')
    Set-CourtHook 'struct GL {' ('#include "quality/courtyard.h"'+[Environment]::NewLine+'struct GL { CourtReplay court;')
    Set-CourtHook 'glClearColor(0,0,0,1);glClear(GL_COLOR_BUFFER_BIT);' 'glClearColor(0,0,0,1);glClear(GL_COLOR_BUFFER_BIT);court.init(display,surface,context,cfg,width,height);'
    Set-CourtHook 'textures.release();' 'court.q.aa.release();textures.release();'
    Set-CourtHook 'const auto r=gl.call(fn,args);' 'gl.court.before(fn,args,gl.framebuffer);const auto r=gl.call(fn,args);'
    Set-CourtHook 'extern "C" int preview_finish(void* ctx,uint32_t frame){' 'extern "C" int preview_finish(void* ctx,uint32_t frame){auto& owner=*static_cast<GL*>(ctx);try{owner.court.finish(frame,owner.framebuffer);}catch(const std::exception& e){owner.error=e.what();return 1;}'
    $source|Set-Content "$d/renderer.cpp"
    & "$bin/clang++.exe" -std=c++20 -O3 -static -DRD_HUD_CONTROLS -DRD_HUD_PROBE -DRD_EFFECTS -DRD_QUALITY -Inative/rd -Inative/preview -Itests/native -Itests/native/postfx "-I$d" "-I$base/include" tests/native/frame.cpp "$d/renderer.cpp" native/preview/audio.cpp "$base/libpreview.a" out/dyn-host/rd.o @libs "$base/libEGL.a" "$base/libGLESv2.a" -luser32 -lws2_32 -luserenv -lbcrypt -lntdll -ldbghelp -lsynchronization -o "$d/run.exe"
    $env:RD_TEST_SIZE='1218x560'
    $env:RD_RATE_TEST='60'
    $env:RD_PAD_PRESET='3'
    $env:RD_TRACE_AUDIO='1'
    $env:RD_AA_ISOLATE='1'
    $env:RD_POST_GPU_WAIT='1'
    $runs=if($DiagnosticOnly){'probe'}else{'base','fx'}
    foreach($name in $runs){
        $env:RD_TEST_PROFILE=(New-Item -ItemType Directory "$d/$name-profile").FullName
        Copy-Item -LiteralPath $paths -Destination $env:RD_TEST_PROFILE
        $env:RD_POST_DIR="$d/$name"
        $env:RD_COURT_FX=if($name -ne 'base'){'1'}else{$null}
        $env:RD_COURT_PRIMARY=if($name -eq 'probe'){'1'}else{$null}
        try{& "$d/run.exe" out/rd-lab/game.so "$base/sample.bin" 2040 "$d/$name.bin" 155 4 *> "$d/$name.log"}
        catch{Get-Content "$d/$name.log" -Tail 6;throw}
        Get-Content "$d/$name.log" | Where-Object {$_ -match '^PASS GLES2|^SESSION |^COURT_VIEW |^COURT_BANDS '}
        if(!(Select-String -Path "$d/$name.log" -Pattern '^PASS GLES2 frames=2040 ' -Quiet)){throw "Bad replay $name"}
    }
    if(($hashes -join ',') -ne ((Get-FileHash -LiteralPath $paths).Hash -join ',')){throw 'Seed changed'}
    'PASS seed hashes preserved'
}finally{
    foreach($v in Get-ChildItem Env:RD_*){[Environment]::SetEnvironmentVariable($v.Name,$null)}
    foreach($key in $prior.Keys){[Environment]::SetEnvironmentVariable($key,$prior[$key])}
    $env:TEMP,$env:TMP,$env:PATH=$old
    Pop-Location
}
