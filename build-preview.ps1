#requires -Version 7.0
# Build and verify the ARM64 campaign test and static preview.
$ErrorActionPreference='Stop'
$PSNativeCommandUseErrorActionPreference=$true
$oldPath=$env:Path
Push-Location $PSScriptRoot
try{
$runtime='.tools/reference/mc2-runtime'
if((git -C $runtime rev-parse HEAD) -ne '096714007fd04f8b0a139bd515f7f99131eba8f9' -or (git -C $runtime status --porcelain -- engine)){throw 'Unexpected game runtime revision'}
if((git -C .tools/reference/dynarmic rev-parse HEAD) -ne 'e6fc9c5d8e6bad0572fd916a734d144d5048258c' -or (git -C .tools/reference/dynarmic status --porcelain)){throw 'Unexpected CPU backend revision'}
if((Get-FileHash out/rd-lab/game.so).Hash -ne 'A3A29A431EDCB77400CB97C5024F2CC4773714279C47351C299E0A4249AB920C'){throw 'Run build-lab.ps1 with the original local inputs'}
. .\env.ps1
$ErrorActionPreference='Stop';$PSNativeCommandUseErrorActionPreference=$true
$hostbin="$pwd\.tools\llvm-mingw-20261215-ucrt-x86_64\bin"
$env:PATH="$hostbin;$env:PATH"
$src='.tools/reference/dynarmic'
$opts=@('-std=c++20','-O3',"-I$src/src","-I$src/externals/mcl/include",'-Inative/rd','-fvisibility=hidden')
$lib=@('src/dynarmic/libdynarmic.a','externals/mcl/src/libmcl.a','externals/fmt/libfmt.a')
$a=$lib | ForEach-Object {"out/dynarmic-arm64/$_"}
$h=($lib+@('externals/zydis/libZydis.a','externals/zydis/zycore/libZycore.a')) | ForEach-Object {"out/dyn-host/$_"}
$arm=@('--target=aarch64-linux-android29','-Wl,-z,max-page-size=16384','-Wl,--exclude-libs,ALL','-Wl,--no-undefined','-static-libstdc++')

$lab='out/rd-preview'
py -B native/preview/pack.py
node native/rd/prepare.mjs --preview
$angle=Get-ChildItem "$env:LOCALAPPDATA/Programs/Microsoft VS Code/*/libEGL.dll" | Where-Object {Test-Path "$($_.DirectoryName)/libGLESv2.dll"} | Sort-Object LastWriteTime -Descending | Select-Object -First 1 -ExpandProperty DirectoryName
if(!$angle){throw 'No local ANGLE'}
$env:PATH="$angle;$env:PATH"
$inc="$env:ANDROID_NDK_HOME/toolchains/llvm/prebuilt/windows-x86_64/sysroot/usr/include"
foreach($k in 'EGL','KHR','GLES2'){
    if(!(Test-Path "$lab/include/$k")){$null=New-Item "$lab/include" -ItemType Directory -Force;Copy-Item "$inc/$k" "$lab/include" -Recurse}
}
foreach($dll in 'libGLESv2','libEGL'){
    $ex=& "$llvm/llvm-readobj.exe" --coff-exports "$angle/$dll.dll"
    $names=$ex | Where-Object {$_ -match '^\s*Name: (gl|egl)\w+'} | ForEach-Object {($_ -split 'Name: ')[1]}
    @("LIBRARY $dll.dll",'EXPORTS')+$names | Set-Content "$lab/$dll.def" -Encoding ascii
    & "$llvm/llvm-dlltool.exe" -m i386:x86-64 -d "$lab/$dll.def" -l "$lab/$dll.a"
}
& "$hostbin/clang++.exe" @opts -static "-I$lab/include" tests/native/blend.cpp native/preview/renderer.cpp "$lab/libEGL.a" "$lab/libGLESv2.a" -luser32 -o "$lab/blend.exe"
& "$lab/blend.exe"
& .tools/rust/bin/rustc.exe --edition=2021 --crate-name preview --crate-type=staticlib --target x86_64-pc-windows-gnu -C panic=abort -C opt-level=2 "$lab/src/lib.rs" -o "$lab/libpreview.a"
& "$hostbin/clang++.exe" @opts -DRD_DRAW_STUDY -static "-I$lab/include" tests/native/frame.cpp native/preview/renderer.cpp native/preview/audio.cpp "$lab/libpreview.a" out/dyn-host/rd.o @h "$lab/libEGL.a" "$lab/libGLESv2.a" -luser32 -lws2_32 -luserenv -lbcrypt -lntdll -ldbghelp -lsynchronization -o "$lab/frame.exe"
foreach($n in 36,72){
    & "$lab/frame.exe" out/rd-lab/game.so "$lab/sample.bin" $n "$lab/frame$n.bin"
    if((Get-Item "$lab/frame$n.bin").Length -ne 1536000){throw "Frame $n not 800x480 RGBA"}
}
if((Get-FileHash "$lab/frame36.bin").Hash -eq (Get-FileHash "$lab/frame72.bin").Hash){throw 'Identical frame captures'}
Write-Host 'PASS two distinct, non-blank native frame readbacks'
$replay=& "$lab/frame.exe" out/rd-lab/game.so "$lab/sample.bin" 360 "$lab/menu.bin" 90
Write-Host $replay
if(!($replay -match 'PASS GLES2 frames=360 .*touches=2 draws=\d{5,} programs=23 ') -or (Get-FileHash "$lab/menu.bin").Hash -eq (Get-FileHash "$lab/frame72.bin").Hash){throw 'Menu transition missing'}
$options=& "$lab/frame.exe" out/rd-lab/game.so "$lab/sample.bin" 550 "$lab/options.bin" 180 0
$window=& "$lab/frame.exe" out/rd-lab/game.so "$lab/sample.bin" 550 - 180 1
Write-Host $options
Write-Host $window
if($window -notmatch '^STOP GLES2 frames=550 .*touches=4 draws=\d{5,} programs=23$' -or
    ($options -replace '^PASS ','STOP ' -replace ' color_bins=\d+$','') -ne $window){throw 'Window and pbuffer replays diverged'}
Write-Host 'PASS EGL window swaps and two taps match offscreen replay'
$mission=& "$lab/frame.exe" out/rd-lab/game.so "$lab/sample.bin" 1680 "$lab/mission.bin" 155 2
Write-Host $mission
if($mission -notmatch '^PASS GLES2 frames=1680 calls=(\d+) read=(\d+) ticks=(\d+) touches=35 draws=(\d+) programs=(\d+) ' -or
    [long]$Matches[1] -lt 450000 -or [long]$Matches[2] -lt 67000000 -or [long]$Matches[3] -lt 2400000000 -or
    [int]$Matches[4] -lt 35000 -or [int]$Matches[5] -lt 46){throw 'First mission did not advance beyond briefing'}
Write-Host 'PASS first mission with simultaneous two-finger drag and staggered releases'
$oldScale=$env:RD_TEST_SCALE
$oldSize=$env:RD_TEST_SIZE
$oldGlyph=$env:RD_ORIGINAL_TEXT
try {
    $env:RD_TEST_SIZE=$null
    $env:RD_ORIGINAL_TEXT=$null
    $env:RD_TEST_SCALE='2'
    $hd=& "$lab/frame.exe" out/rd-lab/game.so "$lab/sample.bin" 1680 "$lab/mission-hd.bin" 155 2
    Write-Host $hd
    if($hd -notmatch '^PASS GLES2 frames=1680 .*touches=35 draws=\d{5,} programs=\d+ ' -or
       (Get-Item "$lab/mission-hd.bin").Length -ne 6144000){throw 'Missing 1600x960 campaign frame'}
    Write-Host 'PASS 1600x960 campaign, two-finger replay and full RGBA readback'
    foreach($size in '1920x1080','2436x1120','3840x2160'){
        $env:RD_TEST_SIZE=$size
        $w,$h=$size.Split('x') | ForEach-Object {[int]$_}
        $frame=& "$lab/frame.exe" out/rd-lab/game.so "$lab/sample.bin" 550 "$lab/menu-$size.bin" 180 0
        if($frame -notmatch '^PASS GLES2 frames=550 .*touches=4 ' -or
           (Get-Item "$lab/menu-$size.bin").Length -ne ($w*$h*4)){throw "Invalid $size menu render"}
        Write-Host "PASS menu $size RGBA readback"
    }
    $env:RD_TEST_SIZE='1920x1080'
    $env:RD_ORIGINAL_TEXT='1'
    & "$lab/frame.exe" out/rd-lab/game.so "$lab/sample.bin" 550 "$lab/menu-original.bin" 180 0
    if((Get-FileHash "$lab/menu-original.bin").Hash -eq (Get-FileHash "$lab/menu-1920x1080.bin").Hash){
        throw 'Glyph toggle did not change the options screen'
    }
}finally{
    $env:RD_TEST_SCALE=$oldScale
    $env:RD_TEST_SIZE=$oldSize
    $env:RD_ORIGINAL_TEXT=$oldGlyph
}
& .tools/rust/bin/rustc.exe --edition=2021 --crate-name lab --crate-type=staticlib --target aarch64-linux-android -C panic=abort -C opt-level=2 "$lab/src/lib.rs" -o "$lab/arm-lab.a"
& "$llvm\clang++.exe" @arm @opts -fPIC -shared '-Wl,-soname,libretro_preview.so' native/preview/jni.cpp native/preview/renderer.cpp native/preview/audio.cpp -laaudio "$lab/arm-lab.a" -Lout/dynarmic-arm64 -lretro_cpu -llog -ldl -lm -lEGL -lGLESv2 -landroid -o "$lab/libretro_preview.so"
& "$llvm\llvm-strip.exe" --strip-unneeded "$lab/libretro_preview.so"
$elf=& "$llvm/llvm-readelf.exe" -h -l -d "$lab/libretro_preview.so"
$loads=@($elf | Where-Object {$_ -match '^\s*LOAD\s'})
if(!($elf -match 'Machine:\s+AArch64') -or !$loads.Count -or ($loads -notmatch '0x4000\s*$') -or ($loads -match 'RWE') -or ($elf -match 'TEXTREL')){throw 'Unexpected preview layout'}
foreach($needed in 'libretro_cpu.so','libEGL.so','libGLESv2.so','libandroid.so'){
    if(!($elf -match ([regex]::Escape("[$needed]")))){throw "Missing dependency $needed"}
}
$sym=& "$llvm/llvm-nm.exe" -D --defined-only "$lab/libretro_preview.so"
if(!($sym -match ' T Java_local_retrodroid_lab_Preview_render$')){throw 'Missing preview JNI bridge'}
if(!($sym -match ' T Java_local_retrodroid_lab_LiveMenu_runWindow$')){throw 'Missing live JNI bridge'}
Write-Host 'PASS preview JNI, EGL, GLES2, ELF segments and 16 KiB alignment'
$env:Path=$oldPath
.\build-cache-lab.ps1 -Preview
.\verify.ps1 -Preview
}finally{
    $env:Path=$oldPath
    Pop-Location
}
