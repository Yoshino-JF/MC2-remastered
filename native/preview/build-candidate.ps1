# Called by build-cache-lab with a fresh workspace. Neither .so comes from a lab probe.
param([Parameter(Mandatory)][ValidatePattern('^cache-lab-[a-f0-9]{32}$')][string]$Workspace,
      [switch]$ShortCompare,[switch]$TouchPreview,[switch]$Economy)
$ErrorActionPreference='Stop'
$PSNativeCommandUseErrorActionPreference=$true
$work="out/$Workspace"
$runtime='.tools/reference/mc2-runtime'
if((git -C $runtime rev-parse HEAD) -ne '096714007fd04f8b0a139bd515f7f99131eba8f9' -or
    (git -C $runtime status --porcelain -- engine)){throw 'Unexpected runtime revision'}
if(Test-Path "$work/src"){throw 'Expected a clean candidate workspace'}
& ./native/rd/build-warm.ps1 -CandidateWork $Workspace -ShortCompare:$ShortCompare
node native/rd/prepare.mjs --preview "--candidate=$Workspace"
Copy-Item out/rd-preview/ranges.tsv $work
$flags=if($ShortCompare){@('--cfg','rd_short_compare')}else{@()}
& .tools/rust/bin/rustc.exe @flags --edition=2021 --crate-name lab --crate-type=staticlib --target aarch64-linux-android -C panic=abort -C opt-level=2 "$work/src/lib.rs" -o "$work/arm-lab.a"
$arm=@('--target=aarch64-linux-android29','-Wl,-z,max-page-size=16384','-Wl,--exclude-libs,ALL','-Wl,--no-undefined','-static-libstdc++')
$dir="$work/lib/arm64-v8a"
if($TouchPreview){$arm+='-DRD_HUD_CONTROLS'}
$renderer='native/preview/renderer.cpp'
if($Economy){
    if(!$TouchPreview -or !$ShortCompare){throw 'Economy requires the short direct HUD build'}
    $renderer=Join-Path $work 'renderer-economy.cpp'
    & ./native/preview/economy-renderer.ps1 -OutputFile $renderer
}
$so="$dir/libretro_preview.so"
Copy-Item "$work/cpu/libretro_cpu.so" $dir
& "$llvm/clang++.exe" @arm -std=c++20 -O3 -Inative/rd -Inative/preview -fvisibility=hidden -fPIC -shared '-Wl,-soname,libretro_preview.so' native/preview/jni.cpp $renderer native/preview/audio.cpp -laaudio "$work/arm-lab.a" "-L$dir" -lretro_cpu -llog -ldl -lm -lEGL -lGLESv2 -landroid -o $so
& "$llvm/llvm-strip.exe" --strip-unneeded $so
$elf=& "$llvm/llvm-readelf.exe" -h -l -d $so
$loads=@($elf -match '^\s*LOAD\s')
if(!($elf -match 'Machine:\s+AArch64') -or !$loads.Count -or ($loads -notmatch '0x4000\s*$') -or ($loads -match 'RWE') -or ($elf -match 'TEXTREL')){throw 'Unexpected preview layout'}
foreach($needed in 'libretro_cpu.so','libEGL.so','libGLESv2.so','libandroid.so','libaaudio.so'){
    if(!($elf -match ([regex]::Escape("[$needed]")))){throw "Missing dependency $needed"}
}
$sym=& "$llvm/llvm-nm.exe" -D $so
if(!($sym -match ' T Java_local_retrodroid_lab_Preview_render$') -or !($sym -match ' T Java_local_retrodroid_lab_LiveMenu_runWindow$')){throw 'Missing JNI bridge'}
if(($sym -match 'rd_compare_count') -or ([bool]($sym -match ' U rd_bind_compare$') -ne [bool]$ShortCompare)){throw 'Unexpected compare ABI'}
Write-Host "PASS candidate workspace $Workspace shortCompare=$ShortCompare"

