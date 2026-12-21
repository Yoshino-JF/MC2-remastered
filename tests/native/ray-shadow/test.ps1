#requires -Version 7.0
param([Parameter(Mandatory)][string]$Serial)
$ErrorActionPreference='Stop'
$PSNativeCommandUseErrorActionPreference=$true
Push-Location "$PSScriptRoot/../../.."
try{
. ./env.ps1
$d='out/rt-shadow-'+[guid]::NewGuid().ToString('N')
New-Item -ItemType Directory $d|Out-Null
Write-Host $d
$sh="$env:ANDROID_NDK_HOME/shader-tools/windows-x86_64"
& "$sh/glslc.exe" -O --target-env=vulkan1.2 tests/native/ray-shadow/shadow.comp -o "$d/shadow.spv"
& "$sh/spirv-val.exe" --target-env vulkan1.2 "$d/shadow.spv"
& "$llvm/clang++.exe" --target=aarch64-linux-android29 -std=c++20 -O2 -Wall -Wextra -Werror -Wno-missing-field-initializers -static-libstdc++ '-Wl,-z,max-page-size=16384' tests/native/ray-shadow/probe.cpp -lvulkan -o "$d/probe"
if($LASTEXITCODE){throw 'native build failed'}
$p='/data/local/tmp/mc2-shadow-'+[guid]::NewGuid().ToString('N')
function Invoke-ShadowDevice { & "$env:ANDROID_HOME/platform-tools/adb.exe" -s $Serial @args; if($LASTEXITCODE){throw "adb failed ($LASTEXITCODE)"} }
Invoke-ShadowDevice shell mkdir $p
try{
    Invoke-ShadowDevice push "$d/probe" "$d/shadow.spv" "$p/"
    Invoke-ShadowDevice shell "cd $p && chmod 700 probe && ./probe" | Tee-Object -FilePath "$d/results.txt"
    if(!(Select-String -Path "$d/results.txt" -Pattern '^PASS device' -Quiet)){throw 'No ray query results'}
    foreach($img in 'on','off'){Invoke-ShadowDevice pull "$p/$img.rgba" "$d/$img.rgba"}
}finally{
    Invoke-ShadowDevice shell rm -f "$p/probe" "$p/shadow.spv" "$p/on.rgba" "$p/off.rgba"
    Invoke-ShadowDevice shell rmdir $p
}
java '-Djava.awt.headless=true' tests/native/ray-shadow/Preview.java $d
Copy-Item tests/native/ray-shadow/index.html "$d/index.html"
}finally{Pop-Location}
