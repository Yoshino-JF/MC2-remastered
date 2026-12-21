#requires -Version 7.0
param([Parameter(Mandatory)][string]$Folder,
      [ValidateSet('menu','prison','oil','burst')][string[]]$Scenes=@('menu','prison','oil','burst'))
$ErrorActionPreference='Stop'
$PSNativeCommandUseErrorActionPreference=$true
$d=(Resolve-Path -LiteralPath $Folder).Path
if(($Scenes|Sort-Object -Unique).Count -ne $Scenes.Count){throw 'Duplicate scene'}
foreach($scene in $Scenes){
    $target=@{menu=330;prison=2375;oil=3900;burst=4020}[$scene]
    $live=$scene -in 'oil','prison'
    foreach($variant in @('-control','')+$(if($live){'-filter'}else{@()})){
        if($null -eq $variant){continue}
        $stem="$d/$scene$variant"
        $log=Get-Content -LiteralPath "$stem.log" -Raw
        if($log -notmatch '(?m)^TARGET .*OpenGL ES 3\..*1280x720' -or $log -notmatch "(?m)^PASS GLES2 frames=$target "){throw "Missing device frame $stem"}
        if($variant -eq '-control'){continue}
        if(!$live){
            if($log -notmatch 'POST bypass unsupported=0 invalid=0' -or (Test-Path "$stem-aa.rgba") -or (Test-Path "$stem-filter.bin")){throw "Unexpected fallback state $scene"}
            continue
        }
        if($log -notmatch 'POST captured 1280x720' -or $log -notmatch '0\.8000 0\.9700' -or !(Test-Path "$stem-depth.rgba")){throw "No world capture $stem"}
        if($variant -eq '-filter'){
            if($log -notmatch 'QUALITY considered=\d+ applied=(\d+) restored=(\d+)' -or [int]$Matches[1] -lt 1 -or $Matches[1] -ne $Matches[2]){throw "Filter restoration $stem"}
        }
    }
    if((Get-FileHash "$d/$scene-control.bin").Hash -ne (Get-FileHash "$d/$scene.bin").Hash){throw "Capture changed $scene"}
}
java '-Djava.awt.headless=true' "$PSScriptRoot/Report.java" $d 1280 720 @Scenes
if($Scenes.Count -eq 4){
    (Get-Content -Raw "$PSScriptRoot/index.html").Replace('MC2　 /　ANGLE','MC2　 /　ANDROID ARM64').Replace('除标注手机的视图外，均为桌面回放。','全部画面来自手机离屏运行的 MC2，增强仅应用于选定帧。') |
        Set-Content "$d/index.html" -Encoding utf8
    & "$PSScriptRoot/check-page.ps1" -Folder $d
}
