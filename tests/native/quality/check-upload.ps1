#requires -Version 7.0
param([switch]$Warp)
$ErrorActionPreference='Stop'
$PSNativeCommandUseErrorActionPreference=$true
Push-Location "$PSScriptRoot/../../.."
$old=@($env:TEMP,$env:TMP,$env:PATH,$env:RD_WARP)
try{
    $d=(New-Item -ItemType Directory -Path ('out/texture-upload-'+[guid]::NewGuid().ToString('N'))).FullName
    Write-Output $d
    $env:TEMP=$env:TMP=$d
    $bin="$pwd/.tools/llvm-mingw-20261215-ucrt-x86_64/bin"
    $angle=Get-ChildItem "$env:LOCALAPPDATA/Programs/Microsoft VS Code/*/libEGL.dll" |
        Where-Object {Test-Path "$($_.DirectoryName)/libGLESv2.dll"} |
        Select-Object -First 1 -ExpandProperty DirectoryName
    if(!$angle){throw 'Missing ANGLE libraries'}
    $env:PATH="$bin;$angle;$env:PATH"
    & "$bin/clang++.exe" -std=c++20 -O2 -static -Inative/preview -Iout/rd-preview/include tests/native/quality/upload-test.cpp out/rd-preview/libEGL.a out/rd-preview/libGLESv2.a -o "$d/upload.exe"
    $env:RD_WARP=$null
    & "$d/upload.exe" | Tee-Object "$d/hardware.txt"
    if($Warp){
        $env:RD_WARP='1'
        & "$d/upload.exe" | Tee-Object "$d/warp.txt"
    }
}finally{$env:TEMP,$env:TMP,$env:PATH,$env:RD_WARP=$old;Pop-Location}
