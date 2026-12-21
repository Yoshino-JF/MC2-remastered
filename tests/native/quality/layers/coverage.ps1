#requires -Version 7.0

$ErrorActionPreference='Stop'
$PSNativeCommandUseErrorActionPreference=$true
Push-Location "$PSScriptRoot/../../../.."
$old=@($env:TEMP,$env:TMP,$env:PATH,$env:RD_WARP)
try{
    $d=(New-Item -ItemType Directory -Path ('out/layer-coverage-'+[guid]::NewGuid().ToString('N'))).FullName
    Write-Output $d
    $env:TEMP=$env:TMP=$d
    $bin="$pwd/.tools/llvm-mingw-20261215-ucrt-x86_64/bin"
    $angle=Get-ChildItem "$env:LOCALAPPDATA/Programs/Microsoft VS Code/*/libEGL.dll" |
        Where-Object {Test-Path "$($_.DirectoryName)/libGLESv2.dll"} |
        Select-Object -First 1 -ExpandProperty DirectoryName
    if(!$angle){throw 'Missing desktop ANGLE libraries'}
    $env:PATH="$bin;$angle;$env:PATH"
    & "$bin/clang++.exe" -std=c++20 -O2 -static -Inative/preview -Iout/rd-preview/include tests/native/quality/layers/coverage.cpp out/rd-preview/libEGL.a out/rd-preview/libGLESv2.a -o "$d/coverage.exe"
    $env:RD_WARP=$null
    & "$d/coverage.exe" | Tee-Object "$d/hardware.txt"
    $env:RD_WARP='1'
    & "$d/coverage.exe" | Tee-Object "$d/warp.txt"
}finally{$env:TEMP,$env:TMP,$env:PATH,$env:RD_WARP=$old;Pop-Location}
