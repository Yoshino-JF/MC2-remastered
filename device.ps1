#requires -Version 7.0
param([switch]$Deploy)
$ErrorActionPreference='Stop'
$PSNativeCommandUseErrorActionPreference=$true
. "$PSScriptRoot\env.ps1"
$devices = @(adb devices | Where-Object {$_ -match '^\S+\s+(device|unauthorized|offline)\b'})
if (!$devices.Count -and !$Deploy) { Write-Host 'No Android device connected.'; return }
if ($devices.Count -ne 1 -or $devices[0] -notmatch '^(\S+)\s+device\b') {
    throw 'Connect exactly one authorized Android device and confirm USB debugging.'
}
$serial = $Matches[1]
function Invoke-Mc2Adb { & "$env:ANDROID_HOME\platform-tools\adb.exe" -s $serial @args }
$model = Invoke-Mc2Adb shell getprop ro.product.model
$api = [int](Invoke-Mc2Adb shell getprop ro.build.version.sdk)
$abis = Invoke-Mc2Adb shell getprop ro.product.cpu.abilist
$page = Invoke-Mc2Adb shell getconf PAGE_SIZE
Write-Host "Device $model  API $api  ABIs $abis  Page size $page"
Invoke-Mc2Adb shell dumpsys webviewupdate | Select-String 'Current WebView package'
if (!$Deploy) { return }
if ($api -lt 29) { throw 'Android 10 or newer is required.' }
$runner = "$PSScriptRoot\out\MC2-Runner-debug.apk"
& "$buildTools\apksigner.bat" verify $runner
Assert-Mc2Manifest $runner
$inputs = [ordered]@{
    'mc2-105.apk'='336735582978C5C670E2741815BD4EDE57C880565A5791BEBFEBC9C95FC4A86D'
    'mc2-105.zip'='963723ED300DC91506CA471D30ADA9CF303A1C144EBED37825FAC9167F35A6A8'
}
foreach ($item in $inputs.GetEnumerator()) {
    if ((Get-FileHash -LiteralPath "$PSScriptRoot\input\$($item.Key)").Hash -ne $item.Value) { throw "Unexpected input $($item.Key)" }
}
$dir='/sdcard/Download/MC2-'+(Get-Date -Format 'yyyyMMdd-HHmmss')
Invoke-Mc2Adb shell mkdir $dir
foreach ($item in $inputs.GetEnumerator()) {
    $remote = if ($item.Key -like '*.apk') { "$dir/01-MC2-APK.bin" } else { "$dir/02-MC2-Data.zip" }
    Invoke-Mc2Adb push "$PSScriptRoot\input\$($item.Key)" $remote
    if ((Invoke-Mc2Adb shell sha256sum $remote).Split(' ')[0] -ne $item.Value) { throw "Transfer mismatch $remote" }
}
# Install only the local runner. The old APK stays an inert .bin input.
Invoke-Mc2Adb install -r $runner
Invoke-Mc2Adb shell am start -W -n local.mc2.runner/.Runner
Write-Host "Select 01-MC2-APK.bin and 02-MC2-Data.zip in $dir"
