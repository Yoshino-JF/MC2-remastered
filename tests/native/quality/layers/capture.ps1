#requires -Version 7.0
# Direct desktop replay only. Only read from the supplied checkpoint.
param([string]$Root='out/rd-corridor-1797736740980')
$ErrorActionPreference='Stop'
$PSNativeCommandUseErrorActionPreference=$true
Push-Location "$PSScriptRoot/../../../.."
$prior=@{}
foreach($v in Get-ChildItem Env:RD_*){$prior[$v.Name]=$v.Value}
$old=@($env:TEMP,$env:TMP,$env:PATH)
try{
    foreach($key in $prior.Keys){[Environment]::SetEnvironmentVariable($key,$null)}
    $seed=(Resolve-Path "$Root/arcade-profile").Path
    $paths=0..3 | ForEach-Object {"$seed/slot$_"}
    $hashes=(Get-FileHash -LiteralPath $paths).Hash
    $d=(New-Item -ItemType Directory -Path ('out/layer-stream-'+[guid]::NewGuid().ToString('N'))).FullName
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
    $code=Get-Content native/preview/renderer.cpp -Raw
    function Add-LayerProbe([string]$key,[string]$patch){
        if($script:code.Split($key,[StringSplitOptions]::None).Length -ne 2){throw "Renderer changed at $key"}
        $script:code=$script:code.Replace($key,$patch)
    }
    Add-LayerProbe 'struct GL {' ('#include "trace.h"'+[Environment]::NewLine+'struct GL { LayerTrace layers;')
    Add-LayerProbe 'const auto r=gl.call(fn,args);' 'gl.layers.before(fn,args,gl.framebuffer,gl.width,gl.height);const auto r=gl.call(fn,args);'
    Add-LayerProbe 'extern "C" int preview_finish(void* ctx,uint32_t frame){' @'
extern "C" int preview_finish(void* ctx,uint32_t frame){
    auto& owner=*static_cast<GL*>(ctx);
    try{owner.layers.finish(frame,owner.framebuffer,owner.width,owner.height);}
    catch(const std::exception& e){owner.error=e.what();return 1;}
'@
    $code | Set-Content "$d/renderer.cpp"
    & "$bin/clang++.exe" -std=c++20 -O3 -static -DRD_HUD_CONTROLS -DRD_HUD_PROBE -Inative/rd -Inative/preview "-I$PSScriptRoot" "-I$base/include" tests/native/frame.cpp "$d/renderer.cpp" native/preview/audio.cpp "$base/libpreview.a" out/dyn-host/rd.o @libs "$base/libEGL.a" "$base/libGLESv2.a" -luser32 -lws2_32 -luserenv -lbcrypt -lntdll -ldbghelp -lsynchronization -o "$d/run.exe"
    $env:RD_TEST_SIZE='1218x560'
    $env:RD_RATE_TEST='60'
    $env:RD_PAD_PRESET='3'
    $env:RD_TRACE_AUDIO='1'
    $env:RD_TEST_PROFILE=(New-Item -ItemType Directory "$d/test-profile").FullName
    Copy-Item -LiteralPath $paths -Destination $env:RD_TEST_PROFILE
    $env:RD_LAYER_OUTPUT=$d
    try{& "$d/run.exe" out/rd-lab/game.so "$base/sample.bin" 2040 "$d/last.bin" 155 4 *> "$d/run.log"}
    catch{Get-Content "$d/run.log" -Tail 8;throw}
    $log=Get-Content "$d/run.log"
    $log | Where-Object {$_ -match '^PASS GLES2|^SESSION '}
    if(!($log -match '^PASS GLES2 frames=2040 ')){throw 'Incomplete replay'}
    if(!($log -match '^SESSION save=65 .*missing=0 errors=0')){throw 'Incomplete session'}
    $words=@($log -match '^LAYERS ')
    if($words.Count -lt 2040){throw 'Missing stream'}
    $words|Set-Content -Encoding ascii "$d/words.txt"
    if(($hashes -join ',') -ne ((Get-FileHash -LiteralPath $paths).Hash -join ',')){throw 'Seed changed'}
    'PASS seed hashes preserved'
}finally{
    foreach($v in Get-ChildItem Env:RD_*){[Environment]::SetEnvironmentVariable($v.Name,$null)}
    foreach($key in $prior.Keys){[Environment]::SetEnvironmentVariable($key,$prior[$key])}
    $env:TEMP,$env:TMP,$env:PATH=$old
    Pop-Location
}
