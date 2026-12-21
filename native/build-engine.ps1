#requires -Version 7.0
param([Parameter(Mandatory=$true)][string]$Work,[switch]$CheckHot,[switch]$TestHot)
$ErrorActionPreference='Stop'
$PSNativeCommandUseErrorActionPreference=$true
$runtime='.tools\reference\mc2-runtime'
if ((git -C $runtime rev-parse HEAD) -ne '096714007fd04f8b0a139bd515f7f99131eba8f9' -or (git -C $runtime status --porcelain -- engine)) {
    throw 'Unexpected upstream engine version'
}
node native/prepare-engine.mjs $Work
$options=@('--edition=2021','--crate-name','mc2engine','--crate-type=cdylib','--target','wasm32-unknown-unknown','-C','panic=abort','-C','opt-level=3','-C','lto=fat','-C','codegen-units=1','-C','strip=symbols')
$options+=@('--remap-path-prefix',"$Work=engine")
if ($CheckHot) { $options+=@('--cfg','check_hot') }
if ($TestHot) {
    Copy-Item -LiteralPath tests\hot-cpu.rs -Destination "$Work\src\hot_cpu.rs"
    Add-Content -LiteralPath "$Work\src\lib.rs" -Value ([Environment]::NewLine+'mod hot_cpu;')
}
& .\.tools\rust\bin\rustc.exe @options "$Work\src\lib.rs" -o "$Work\assets\mc2hot.wasm"
