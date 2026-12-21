#requires -Version 7.0
param([Parameter(Mandatory)][string]$Serial,[string]$Frames,[switch]$Motion)
$ErrorActionPreference='Stop'
$PSNativeCommandUseErrorActionPreference=$true
if($Motion -and $Frames){throw 'Use -Frames or -Motion separately'}
if($Frames){$Frames=(Resolve-Path -LiteralPath $Frames).Path}
Push-Location "$PSScriptRoot/../../.."
try{
    . ./env.ps1
    $id=[guid]::NewGuid().ToString('N')
    $d="out/quality-device-$id"
    New-Item -ItemType Directory $d | Out-Null
    Write-Output $d
    & "$llvm/clang++.exe" --target=aarch64-linux-android29 -std=c++20 -DRD_QUALITY -O2 -Wall -Wextra -Werror -static-libstdc++ '-Wl,-z,max-page-size=16384' tests/native/quality/device.cpp -lEGL -lGLESv2 -o "$d/probe"
    $p="/data/local/tmp/rd-quality-$id"
    function Invoke-QualityDevice { & "$env:ANDROID_HOME/platform-tools/adb.exe" -s $Serial @args; if($LASTEXITCODE){throw "adb failed ($LASTEXITCODE)"} }
    if((Invoke-QualityDevice shell getprop ro.product.model).Trim() -ne 'M610BB'){throw 'Wrong device'}
    if(Invoke-QualityDevice shell "ls -d /data/local/tmp/rd-* 2>/dev/null || true"){throw 'Another RetroDroid test is present'}
    if(Invoke-QualityDevice shell "dumpsys activity activities | grep -E 'topResumedActivity|mResumedActivity' | grep 'local.mc2.runner' || true"){throw 'Runner is foreground'}
    Invoke-QualityDevice shell mkdir $p
    try{
        Invoke-QualityDevice shell mkdir -p "$p/tests/native/quality"
        Invoke-QualityDevice push "$d/probe" "$p/probe"
        Invoke-QualityDevice push tests/native/quality/edge.frag "$p/tests/native/quality/edge.frag"
        Invoke-QualityDevice shell chmod 700 "$p/probe"
        $cases=if($Frames){'oil','prison'}else{'patterns'}
        foreach($scene in $cases){
            $mode=if($Motion){'motion'}else{''}
            if($Frames){
                $inputs=@{input='scene';final='pass';expected='mask';reference='aa'}
                foreach($tag in $inputs.Keys){
                    $file=Join-Path $Frames "$scene-$($inputs[$tag]).rgba"
                    if((Get-Item -LiteralPath $file).Length -ne (1280*720*4)){throw "Expected 1280x720 $file"}
                    Invoke-QualityDevice push $file "$p/check-$tag.rgba"
                }
                $mode='replay'
            }
            $result=Invoke-QualityDevice shell "cd $p && ./probe $mode"
            @($scene)+$result | Tee-Object -Append -FilePath "$d/results.txt"
            if(!($result -match '^PASS ') -or ($Frames -and !($result -match '^REPLAY '))){throw 'device checks missing'}
            if($Motion -and (@($result -match '^MOTION ').Count -ne 4 -or !($result -match '^RESTORE '))){throw 'motion checks missing'}
            if($Frames){Invoke-QualityDevice pull "$p/check-aa.rgba" "$d/$scene-aa.rgba"}
        }
    }finally{
        $files=@('pass','scene','opaque','mask','aa','input','final','expected','reference') | ForEach-Object {"$p/check-$_.rgba"}
        Invoke-QualityDevice shell rm -f "$p/probe" "$p/tests/native/quality/edge.frag" @files
        Invoke-QualityDevice shell rmdir "$p/tests/native/quality" "$p/tests/native" "$p/tests" "$p"
    }
    if($Frames){
        java '-Djava.awt.headless=true' tests/native/quality/Report.java $d 1280 720 --mobile
        foreach($name in 'oil','prison'){
            foreach($tag in 'original','af','aa','combined','pair','map'){
                Copy-Item -LiteralPath "$Frames/$name-$tag.png" -Destination $d
            }
        }
        foreach($file in 'menu-original.png','burst-original.png'){
            Copy-Item -LiteralPath "$Frames/$file" -Destination $d
        }
        Get-Content "$Frames/metrics.txt","$d/results.txt" | Set-Content "$d/metrics.txt"
        (Get-Content -Raw "$PSScriptRoot/index.html").Replace('id="mobile" hidden','id="mobile"').Replace('MC2　 /　ANGLE','MC2　 /　ANGLE + ANDROID') |
            Set-Content "$d/index.html" -Encoding utf8
    }
}finally{Pop-Location}
