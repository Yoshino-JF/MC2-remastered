# Run after build-preview.ps1, with a copy of a desktop mission 2 checkpoint.
param([Parameter(Mandatory)][string]$ProfileDir)
$ErrorActionPreference='Stop'
$PSNativeCommandUseErrorActionPreference=$true
Push-Location "$PSScriptRoot/../.."
$prior=@{}
foreach($v in Get-ChildItem Env:RD_*){$prior[$v.Name]=$v.Value}
$oldPath=$env:PATH
try{
    foreach($v in $prior.Keys){[Environment]::SetEnvironmentVariable($v,$null)}
    $angle=Get-ChildItem "$env:LOCALAPPDATA/Programs/Microsoft VS Code/*/libEGL.dll" |
        Where-Object {Test-Path "$($_.DirectoryName)/libGLESv2.dll"} |
        Sort-Object LastWriteTime -Descending | Select-Object -First 1 -ExpandProperty DirectoryName
    if(!$angle){throw 'No local ANGLE'}
    $env:PATH="$angle;$env:PATH"
    $work="out/rd-pause-"+[guid]::NewGuid().ToString('N')
    Write-Host "Pause replay $work"
    $slots=@(Get-ChildItem "$ProfileDir/slot[0-3]" -File)
    if($slots.Count -ne 4){throw 'Expected all four desktop slots'}
    $env:RD_RATE_TEST='60'
    $env:RD_TRACE_AUDIO='1'
    foreach($test in 'reference','interrupt','exit'){
        $p="$work/$test"
        $env:RD_TEST_PROFILE=(New-Item -ItemType Directory -Path "$p-profile" -Force).FullName
        $slots | Copy-Item -Destination $env:RD_TEST_PROFILE
        if($test -ne 'reference'){$env:RD_PAUSE_TEST='1'}
        if($test -eq 'exit'){$env:RD_PAUSE_EXIT='1'}
        if($test -eq 'exit'){
            # A stopped window has no pixels to read back at frame zero.
            $env:RD_RATE_TEST=$null
            & out/rd-preview/frame.exe out/rd-lab/game.so out/rd-preview/sample.bin 550 - 180 1 *>"$p.log"
        }else{
            & out/rd-preview/frame.exe out/rd-lab/game.so out/rd-preview/sample.bin 4460 "$p.bin" 155 4 *>"$p.log"
        }
        $lines=Get-Content "$p.log"
        $calls=@($lines -match '^RESUME_TEST$').Count
        if($test -eq 'exit'){
            if($calls -ne 1 -or !($lines -match 'STOP GLES2 frames=0 ')){throw "Pause exit failed $p"}
            Write-Host 'PASS stopped while suspended'
            continue
        }
        if(!($lines -match '^PASS GLES2 frames=4460 ') -or !($lines -match 'M16cues=30 spanMs=2417')){throw "Incomplete route $p"}
        $events=@($lines -match '^(STAMP |INPUT |SESSION |oilMs |PASS GLES2 )')
        $evidence=($events -join "`n")+(Get-FileHash "$p.bin").Hash
        foreach($i in 0..3){$evidence+=(Get-FileHash "$p-profile/slot$i").Hash}
        if($test -eq 'reference'){
            if($calls){throw 'Unexpected baseline pause'}
            $base=$evidence
        }elseif($calls -ne 7 -or $base -cne $evidence){throw "Replay diverged $p"}
        Write-Host "PASS $test, $calls suspensions, $($events.Count) events, four slots and final frame"
    }
}finally{
    $env:PATH=$oldPath
    foreach($v in Get-ChildItem Env:RD_*){[Environment]::SetEnvironmentVariable($v.Name,$null)}
    foreach($v in $prior.Keys){[Environment]::SetEnvironmentVariable($v,$prior[$v])}
    Pop-Location
}
