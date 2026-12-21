#requires -Version 7.0
param([Parameter(Mandatory)][string]$Serial)
$ErrorActionPreference='Stop'
$PSNativeCommandUseErrorActionPreference=$true
Push-Location "$PSScriptRoot/../../.."
try{
    . ./env.ps1
    $id=[guid]::NewGuid().ToString('N')
    $d="out/postfx-device-$id"
    New-Item -ItemType Directory $d | Out-Null
    Write-Output $d
    & "$llvm/clang++.exe" --target=aarch64-linux-android29 -std=c++20 -O2 -Wall -Wextra -Werror -static-libstdc++ '-Wl,-z,max-page-size=16384' tests/native/postfx/device.cpp -lEGL -lGLESv2 -o "$d/probe"
    $p="/data/local/tmp/rd-fx-$id"
    function Invoke-PostDevice { & "$env:ANDROID_HOME/platform-tools/adb.exe" -s $Serial @args; if($LASTEXITCODE){throw "adb failed ($LASTEXITCODE)"} }
    Invoke-PostDevice shell mkdir $p
    try{
        Invoke-PostDevice shell mkdir -p "$p/tests/native/postfx"
        Invoke-PostDevice push "$d/probe" "$p/probe"
        Invoke-PostDevice push tests/native/postfx/scene.frag "$p/tests/native/postfx/scene.frag"
        Invoke-PostDevice shell "cd $p && chmod 700 probe && ./probe" | Tee-Object -FilePath "$d/results.txt"
        if(!(Select-String -Path "$d/results.txt" -Pattern '^PASS ' -Quiet)){throw 'device checks missing'}
    }finally{
        $files=@('pass','scene','opaque','fx','depth','mask','tone','cavity') | ForEach-Object {"$p/check-$_.rgba"}
        Invoke-PostDevice shell rm -f "$p/probe" "$p/tests/native/postfx/scene.frag" @files
        Invoke-PostDevice shell rmdir "$p/tests/native/postfx" "$p/tests/native" "$p/tests" "$p"
    }
}finally{Pop-Location}
