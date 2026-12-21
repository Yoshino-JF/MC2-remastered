#requires -Version 7.0
param([switch]$Render,[switch]$Match,[switch]$CacheLab,[switch]$Preview)
$ErrorActionPreference='Stop'
$PSNativeCommandUseErrorActionPreference=$true
. "$PSScriptRoot\env.ps1"
Push-Location $PSScriptRoot
try {
    foreach ($abi in 'arm64-v8a','armeabi-v7a') {
        cmake -S native -B "out\$abi" -G Ninja "-DCMAKE_TOOLCHAIN_FILE=$env:ANDROID_NDK_HOME/build/cmake/android.toolchain.cmake" "-DANDROID_ABI=$abi" "-DANDROID_PLATFORM=android-29" -DCMAKE_BUILD_TYPE=Release
        cmake --build "out\$abi"
        $segments = @(llvm-readelf -l "out\$abi\libabi_check.so" | Where-Object {$_ -match '^\s*LOAD\s'})
        if (!$segments.Count) { throw "Missing ELF segments for $abi" }
        if ($abi -eq 'arm64-v8a' -and ($segments | Where-Object { $_ -notmatch '0x4000\s*$' })) { throw 'Expected 16 KB ELF alignment' }
        Write-Host "$abi compile and link OK"
    }
    $apk=if($Preview){'out\MC2-Runner-v0.8.0-native.apk'}elseif($CacheLab){'out\MC2-Runner-v0.4.8-cache.apk'}else{'out\MC2-Runner-debug.apk'}
    & "$buildTools\apksigner.bat" verify --verbose $apk
    & "$buildTools\zipalign.exe" -c -P 16 4 $apk
    $manifest = & "$buildTools\aapt.exe" dump badging $apk
    Assert-Mc2Manifest $apk
    $manifest | Where-Object { $_ -match "^package:|^sdkVersion:|^targetSdkVersion:|^launchable-activity:" }
    $dst = (New-Item -ItemType Directory -Path ("out\test-"+[guid]::NewGuid().ToString('N'))).FullName
    [IO.Compression.ZipFile]::ExtractToDirectory("$PWD\$apk",$dst)
    node .\tests\local-import.mjs $dst
    if($CacheLab -or $Preview){
        javac -encoding UTF-8 -d $dst native/lab/CachedLibrary.java tests/native/CacheTest.java
        java -ea -cp $dst local.retrodroid.lab.CacheTest "$dst/cache-transfer.txt"
        if($Preview){
            javac -encoding UTF-8 -classpath $dst -d $dst native/preview/PreviewInput.java out/rd-preview/PreviewPlan.java tests/native/PreviewTest.java
            java -ea -cp $dst local.retrodroid.lab.PreviewTest "$dst/cache-transfer.txt" out/rd-preview/sample.bin
            javac -encoding UTF-8 -d $dst native/preview/MenuInput.java native/preview/RenderMode.java native/preview/Warmup.java tests/native/MenuTest.java
            java -ea -cp $dst local.retrodroid.lab.MenuTest
        }
    }
    if($Preview){
        node tests/native/launcher.mjs $dst
        foreach($script in 'native-launch','native-frame','local-game','cache-lab','ranges'){node --check "$dst\assets\$script.js"}
    }else{
        node .\tests\session.mjs $dst
        node .\tests\practice.mjs $dst
        node .\tests\diagnostics.mjs $dst
        node .\tests\frames.mjs $dst
        node .\tests\touch-layout.mjs $dst
        foreach ($script in 'main','worker','diagnostics') { node --check "$dst\assets\$script.js" }
        javac -encoding UTF-8 -d $dst app\LanPipe.java tests\RoomTest.java
        java -ea -cp $dst local.mc2.runner.RoomTest
    }
    if ($Render) {
        if($Preview){node tests/native/launcher-render.mjs $dst}
        else{node .\smoke.mjs $dst}
    }
    if ($Match) {
        if($Preview){throw 'The native-only APK has no WebView match entry. Run the legacy build for -Match.'}
        node .\smoke.mjs $dst --match
    }
    & .\device.ps1
} finally { Pop-Location }
