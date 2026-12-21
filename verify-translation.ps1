#requires -Version 7.0
# Standalone Android ARM64 prototype. The launcher does not bundle this library.
$ErrorActionPreference='Stop'
$PSNativeCommandUseErrorActionPreference=$true
. "$PSScriptRoot\env.ps1"
Push-Location $PSScriptRoot
try {
    $runtime='.tools\reference\mc2-runtime'
    if ((git -C $runtime rev-parse HEAD) -ne '096714007fd04f8b0a139bd515f7f99131eba8f9' -or (git -C $runtime status --porcelain -- engine)) {
        throw 'Unexpected upstream engine version'
    }
    $rust='.tools\rust\bin\rustc.exe'
    $out='out\arm-probe'
    $null=New-Item -ItemType Directory -Force $out
    $options=@('--edition=2021','--target=aarch64-linux-android','-C','panic=abort','-C','opt-level=2')
    & $rust @options --crate-type=rlib --crate-name mc2engine "$runtime\engine\src\lib.rs" -o "$out\libmc2engine.rlib"
    $so="$out\libmc2_translate.so"
    & $rust @options --crate-type=cdylib -C "linker=$llvm\clang.exe" -C link-arg=--target=aarch64-linux-android29 -C link-arg=-nostdlib -C link-arg=-Wl,-z,max-page-size=16384 native\arm_translate.rs -o $so
    $entry=llvm-nm -D $so | Where-Object {$_ -match ' T mc2_translate$'}
    if (!$entry -or (llvm-nm -D --undefined-only $so)) {throw 'Expected a standalone translator'}
    # Local test dependency: py -m pip install --target .tools\arm-test unicorn==2.1.4
    py -B tests\arm_translate.py $so ($entry.Split(' ')[0])
    $testDir=(New-Item -ItemType Directory -Path ("out\cpu-test-"+[guid]::NewGuid().ToString('N'))).FullName
    $null=New-Item -ItemType Directory "$testDir\assets"
    .\native\build-engine.ps1 -Work $testDir -TestHot
    node tests\hot.mjs "$testDir\assets\mc2hot.wasm"
} finally { Pop-Location }
