#requires -Version 7.0
$ErrorActionPreference='Stop'
$PSNativeCommandUseErrorActionPreference=$true
Push-Location "$PSScriptRoot/../../.."
$temp=$env:TEMP
$tmp=$env:TMP
try{
    $d=(New-Item -ItemType Directory -Path ('out/texture-cache-test-'+[guid]::NewGuid().ToString('N'))).FullName
    $env:TEMP=$env:TMP=$d
    $bin="$pwd/.tools/llvm-mingw-20261215-ucrt-x86_64/bin"
    $options=@('-std=c++20','-O2','-static','-Inative/preview','-Iout/rd-preview/include')
    & "$bin/clang++.exe" @options tests/native/texture-study-test.cpp -o "$d/study.exe"
    & "$d/study.exe"
    & "$bin/clang++.exe" @options tests/native/quality/cache-test.cpp -o "$d/cache.exe"
    $root=(New-Item -ItemType Directory -Path "$d/files").FullName
    & "$d/cache.exe" $root
}finally{$env:TEMP=$temp;$env:TMP=$tmp;Pop-Location}
