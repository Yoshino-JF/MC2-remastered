#requires -Version 7.0
param([string]$Capture,[string]$Reference='out/quality-court-abe96b19a2164b38a106d8ec58b18c16')
$ErrorActionPreference='Stop'
$PSNativeCommandUseErrorActionPreference=$true
Push-Location "$PSScriptRoot/../../../.."
$old=@($env:TEMP,$env:TMP)
try{
    $d=(New-Item -ItemType Directory -Path ('out/layer-verify-'+[guid]::NewGuid().ToString('N'))).FullName
    Write-Output $d
    $env:TEMP=$env:TMP=$d
    $bin="$pwd/.tools/llvm-mingw-20261215-ucrt-x86_64/bin"
    & "$bin/clang++.exe" -std=c++20 -O2 -static -Wall -Wextra -Werror "$PSScriptRoot/verify.cpp" -o "$d/verify.exe"
    $inputs=@()
    if($Capture){$inputs=@($Capture,$Reference)}
    & "$d/verify.exe" @inputs | Tee-Object "$d/result.txt"
}finally{
    $env:TEMP,$env:TMP=$old
    Pop-Location
}
