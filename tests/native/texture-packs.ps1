#requires -Version 7.0
# Run after build-preview.ps1. Optional profile must be a desktop oilrig test save.
param([string]$ProfileDir,[switch]$Uhd)
$ErrorActionPreference='Stop'
$PSNativeCommandUseErrorActionPreference=$true
Push-Location "$PSScriptRoot/../.."
$vars='PATH','TEMP','TMP','RD_DRAW_FRAMES','RD_TEST_SIZE','RD_TEST_SCALE','RD_RATE_TEST','RD_TRACE_AUDIO','RD_TEXTURE_PACK','RD_TEST_PROFILE'
$prior=@{}
foreach($name in $vars){$prior[$name]=[Environment]::GetEnvironmentVariable($name)}
try {
    . .\env.ps1
    $qa=(New-Item -ItemType Directory -Path ('out/rd-tex-'+[guid]::NewGuid().ToString('N'))).FullName
    Write-Host "Test directory $qa"
    $bin="$pwd/.tools/llvm-mingw-20261215-ucrt-x86_64/bin"
    $angle=Get-ChildItem "$env:LOCALAPPDATA/Programs/Microsoft VS Code/*/libEGL.dll" |
        Where-Object {Test-Path "$($_.DirectoryName)/libGLESv2.dll"} |
        Sort-Object LastWriteTime -Descending | Select-Object -First 1 -ExpandProperty DirectoryName
    if(!$angle){throw "Missing ANGLE"}
    $env:PATH="$bin;$angle;$env:PATH"
    javac -encoding UTF-8 -d "$qa/classes" native/preview/TexturePack.java tests/native/TextureTest.java
    java -ea -cp "$qa/classes" local.retrodroid.lab.TextureTest "$qa"
    $lab='out/rd-preview'
    & "$bin/clang++.exe" -std=c++20 -O2 -static "-I$lab/include" tests/native/texture-filter.cpp "$lab/libEGL.a" "$lab/libGLESv2.a" -o "$qa/filter.exe"
    foreach($scale in 2,4){& "$qa/filter.exe" "$qa/pack$scale/textures-v1.bin"}
    if(!$ProfileDir){return}
    $env:RD_DRAW_FRAMES=$null
    $env:RD_TEST_SCALE='1'
    $env:RD_RATE_TEST=if($Uhd){'90'}else{'60'}
    $env:RD_TEST_SIZE=if($Uhd){'3840x2160'}else{'800x480'}
    $env:RD_TRACE_AUDIO='1'
    $hash=@{}
    foreach($case in 'original','bad','pack2','pack4'){
        $env:RD_TEST_PROFILE=(New-Item -ItemType Directory -Path "$qa/session-$case").FullName
        Copy-Item "$ProfileDir/slot[0-3]" $env:RD_TEST_PROFILE
        $env:RD_TEXTURE_PACK=switch($case){
            'original' {$null}
            'bad' {"$qa/corrupt.bin"}
            default {"$qa/$case/textures-v1.bin"}
        }
        & "$lab/frame.exe" out/rd-lab/game.so "$lab/sample.bin" 3900 "$qa/$case.bin" 155 4 *> "$qa/$case.log"
        $lines=Get-Content "$qa/$case.log"
        if(!($lines -match '^PASS GLES2 frames=') -or !($lines -match '^oilMs voice=\d+ reload=\d+ line6=\d+')){
            throw "Failed to enter oilrig in $case"
        }
        if($case -like 'pack*'){
            $scale=$case.Substring(4)
            if(!($lines -match "^tex m16=$($scale)x arms=2x hits=2 fallback=0 .*m16Draws=[1-9]\d* armsDraws=[1-9]\d* weaponKept=[1-9]")){throw "Missed texture in $case"}
        }
        if($case -eq 'bad' -and !($lines -match '^tex .*hits=0 .*fallback=1 ')){throw 'Expected CRC fallback'}
        $hash[$case]=(Get-FileHash "$qa/$case.bin").Hash
    }
    if($hash.original -ne $hash.bad -or $hash.original -eq $hash.pack2 -or
       $hash.original -eq $hash.pack4 -or $hash.pack2 -eq $hash.pack4){throw 'Unexpected frame comparison'}
    Write-Host 'PASS oilrig, 2x/4x scoped draws and pixel-identical CRC fallback'
    # The level-one pistol samples another region of the M16 atlas.
    $env:RD_RATE_TEST='60'
    $env:RD_TEST_SIZE='800x480'
    foreach($case in 'pistol','pistol4'){
        $env:RD_TEST_PROFILE=(New-Item -ItemType Directory -Path "$qa/session-$case").FullName
        $env:RD_TEXTURE_PACK=if($case -eq 'pistol4'){"$qa/pack4/textures-v1.bin"}else{$null}
        & "$lab/frame.exe" out/rd-lab/game.so "$lab/sample.bin" 2451 "$qa/$case.bin" 155 2 *> "$qa/$case.log"
        $lines=Get-Content "$qa/$case.log"
        if(!($lines -match '^PASS GLES2 frames=2451 ')){throw "Pistol scene failed in $case"}
        if($case -eq 'pistol4' -and !($lines -match '^tex .*hits=0 fallback=0 uploadUs=0 m16Draws=0 armsDraws=0 weaponKept=[1-9]')){
            throw 'Shared atlas was not preserved'
        }
        $hash[$case]=(Get-FileHash "$qa/$case.bin").Hash
    }
    if($hash.pistol -ne $hash.pistol4){throw 'Pistol changed with rifle pack enabled'}
    Write-Host 'PASS pistol handoff identical with 4x rifle override on/off'
}finally{
    foreach($name in $vars){[Environment]::SetEnvironmentVariable($name,$prior[$name])}
    Pop-Location
}
