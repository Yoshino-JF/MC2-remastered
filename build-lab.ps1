#requires -Version 7.0
# Standalone diagnostic package. Does not install, deploy or modify the playable runner.
param([switch]$Setup,[string]$Samples)
$ErrorActionPreference='Stop'
$PSNativeCommandUseErrorActionPreference=$true
$oldPath=$env:Path
Push-Location $PSScriptRoot
try{
. .\env.ps1
if($Setup -and !(Test-Path .tools/rust/lib/rustlib/x86_64-pc-windows-gnu/lib)){
$gnu='rust-std-1.100.1-x86_64-pc-windows-gnu'
$archive=".tools/downloads/$gnu.tar.xz"
if(!(Test-Path $archive)){curl.exe -fsSL --retry 2 --max-time 100 -o $archive "https://static.rust-lang.org/dist/2026-11-27/$gnu.tar.xz"}
if((Get-FileHash $archive).Hash -ne '3a0f58898d137dd68c8cfc3533989914420d7f4135cde62fbefec2d9a83058d6'){throw 'Unexpected Rust std archive'}
tar.exe -xf $archive -C .tools/rust --strip-components=2 "$gnu/rust-std-x86_64-pc-windows-gnu/lib"
Test-Path .tools/rust/lib/rustlib/x86_64-pc-windows-gnu/lib
}
.\verify-native.ps1 -Setup:$Setup -Samples $Samples
$hostbin="$pwd\.tools\llvm-mingw-20261215-ucrt-x86_64\bin"
$env:PATH="$hostbin;$env:PATH"
$src='.tools/reference/dynarmic'
$opts=@('-std=c++20','-O3',"-I$src/src","-I$src/externals/mcl/include",'-Inative/rd','-fvisibility=hidden')
$lib=@('src/dynarmic/libdynarmic.a','externals/mcl/src/libmcl.a','externals/fmt/libfmt.a')
$a=$lib | ForEach-Object {"out/dynarmic-arm64/$_"}
$h=($lib+@('externals/zydis/libZydis.a','externals/zydis/zycore/libZycore.a')) | ForEach-Object {"out/dyn-host/$_"}
$arm=@('--target=aarch64-linux-android29','-Wl,-z,max-page-size=16384','-Wl,--exclude-libs,ALL','-Wl,--no-undefined','-static-libstdc++')

node native/rd/prepare.mjs
$lab='out/rd-lab'
& .tools/rust/bin/rustc.exe --edition=2021 --crate-name lab --crate-type=staticlib --target x86_64-pc-windows-gnu -C panic=abort -C opt-level=2 "$lab/src/lib.rs" -o "$lab/liblab.a"
& "$hostbin\clang++.exe" @opts -static tests/native/boot.cpp tests/native/session.cpp "$lab/liblab.a" out/dyn-host/rd.o @h -lws2_32 -luserenv -lbcrypt -lntdll -ldbghelp -lsynchronization -o "$lab/boot.exe"
Add-Type -AssemblyName System.IO.Compression.FileSystem
$apk=[IO.Compression.ZipFile]::OpenRead("$pwd/input/mc2-105.apk")
try{[IO.Compression.ZipFileExtensions]::ExtractToFile($apk.GetEntry('lib/armeabi-v7a/libsandstorm2.so'),"$pwd/$lab/game.so",$true)}finally{$apk.Dispose()}
if((Get-FileHash "$lab/game.so").Hash -ne 'a3a29a431edcb77400cb97c5024f2cc4773714279c47351c299e0a4249ab920c'){throw 'Wrong APK'}
& "$lab/boot.exe" "$lab/game.so"
& .tools/rust/bin/rustc.exe --edition=2021 --crate-name lab --crate-type=staticlib --target aarch64-linux-android -C panic=abort -C opt-level=2 "$lab/src/lib.rs" -o "$lab/arm-lab.a"
& "$llvm\clang++.exe" @arm @opts -fPIC -shared '-Wl,-soname,libretro_lab.so' native/lab/lab.cpp tests/native/session.cpp "$lab/arm-lab.a" -Lout/dynarmic-arm64 -lretro_cpu -llog -ldl -lm -o "$lab/libretro_lab.so"
& "$llvm\llvm-strip.exe" --strip-unneeded "$lab/libretro_lab.so"

$elf=& "$llvm\llvm-readelf.exe" -h -l -d "$lab/libretro_lab.so"
$loads=@($elf | Where-Object {$_ -match '^\s*LOAD\s'})
if(!($elf -match 'Machine:\s+AArch64') -or !$loads.Count -or ($loads -notmatch '0x4000\s*$') -or ($loads -match 'RWE') -or ($elf -match 'TEXTREL')){throw 'Unexpected lab layout'}
$symbols=& "$llvm\llvm-nm.exe" -D --defined-only "$lab/libretro_lab.so"
if(!($symbols -match ' T Java_local_retrodroid_lab_Lab_check$')){throw 'Missing JNI entry point'}
$work=(New-Item -ItemType Directory -Path ("$lab/build-"+[guid]::NewGuid().ToString('N'))).FullName
$null=New-Item -ItemType Directory "$work/classes","$work/dex","$work/lib/arm64-v8a"
Copy-Item out/dynarmic-arm64/libretro_cpu.so,"$lab/libretro_lab.so" "$work/lib/arm64-v8a"
javac '-J-Duser.language=en' --release 17 -encoding UTF-8 -classpath $androidJar -d "$work/classes" native/lab/Lab.java native/lab/CachedLibrary.java
jar --create --file "$work/lab.jar" -C "$work/classes" .
& "$buildTools/d8.bat" --min-api 29 --lib $androidJar --output "$work/dex" "$work/lab.jar"
& "$buildTools/aapt2.exe" link -I $androidJar --manifest native/lab/AndroidManifest.xml -o "$work/base.apk"
jar --update --file "$work/base.apk" -C "$work/dex" classes.dex -C $work lib
& "$buildTools/zipalign.exe" -P 16 4 "$work/base.apk" "$work/aligned.apk"
$apk="$work/lab.apk"
& "$buildTools/apksigner.bat" sign --ks .tools/runner-debug.jks --ks-pass pass:android --out $apk "$work/aligned.apk"
& "$buildTools/apksigner.bat" verify --verbose $apk
& "$buildTools/zipalign.exe" -c -P 16 4 $apk
$info=& "$buildTools/aapt.exe" dump badging $apk
if(!($info -match "^package: name='local.retrodroid.lab'") -or !($info -match "^launchable-activity: name='local.retrodroid.lab.Lab'") -or ($info -match '^uses-permission')){throw 'Package or permission mismatch'}
$zip=[IO.Compression.ZipFile]::OpenRead($apk)
try{
    $payload=@($zip.Entries | Where-Object {$_.Name -and $_.FullName -notlike 'META-INF/*'} | ForEach-Object {$_.FullName} | Sort-Object)
    if(($payload -join ',') -ne 'AndroidManifest.xml,classes.dex,lib/arm64-v8a/libretro_cpu.so,lib/arm64-v8a/libretro_lab.so,resources.arsc'){throw "Unexpected payload $payload"}
    if($zip.GetEntry('resources.arsc').Length -ne 40){throw 'Expected empty resource table'}
}finally{$zip.Dispose()}
Write-Host 'PASS Offline lab only, no permissions, no game library or data'
Copy-Item $apk out/RetroDroid-Lab-v0.5.0-1.apk -Force
Get-FileHash out/RetroDroid-Lab-v0.5.0-1.apk | Format-List Path,Hash
}finally{
    $env:PATH=$oldPath
    Pop-Location
}
