#requires -Version 7.0
param([string]$Captures="$PSScriptRoot/../../../out/quality-runtime-4e22d633232744a1a3d356319b44e023",[switch]$Warp)
$ErrorActionPreference='Stop'
$PSNativeCommandUseErrorActionPreference=$true
$sourceDir=(Resolve-Path -LiteralPath $Captures).Path
Push-Location "$PSScriptRoot/../../.."
$old=@($env:TEMP,$env:TMP,$env:PATH,$env:RD_WARP,$env:RD_AA_ISOLATE,$env:RD_POST_GPU_WAIT)
try{
    $d=(New-Item -ItemType Directory -Path ('out/desktop-post-'+[guid]::NewGuid().ToString('N'))).FullName
    Write-Output $d
    $env:TEMP=$env:TMP=$d
    $bin="$pwd/.tools/llvm-mingw-20261215-ucrt-x86_64/bin"
    $angle=Get-ChildItem "$env:LOCALAPPDATA/Programs/Microsoft VS Code/*/libEGL.dll" |
        Where-Object {Test-Path "$($_.DirectoryName)/libGLESv2.dll"} |
        Select-Object -First 1 -ExpandProperty DirectoryName
    if(!$angle){throw 'Missing desktop ANGLE libraries'}
    $env:PATH="$bin;$angle;$env:PATH"
    & "$PSScriptRoot/assemble-shader.ps1" -Effects | Set-Content "$d/edge.frag" -Encoding utf8
    & "$bin/clang++.exe" -std=c++20 -O2 -static -Inative/preview -Iout/rd-preview/include tests/native/quality/desktop-replay.cpp out/rd-preview/libEGL.a out/rd-preview/libGLESv2.a -o "$d/replay.exe"
    $env:RD_AA_ISOLATE=$env:RD_POST_GPU_WAIT='1'
    $env:RD_WARP=$null
    & "$d/replay.exe" $sourceDir "$d/edge.frag" | Tee-Object "$d/hardware.txt"
    if($Warp){
        $env:RD_WARP='1'
        & "$d/replay.exe" $sourceDir "$d/edge.frag" | Tee-Object "$d/warp.txt"
    }
}finally{
    $env:TEMP,$env:TMP,$env:PATH,$env:RD_WARP,$env:RD_AA_ISOLATE,$env:RD_POST_GPU_WAIT=$old
    Pop-Location
}
