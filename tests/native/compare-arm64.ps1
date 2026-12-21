# Run only our synthetic import tests. No game data, app lifecycle or saved state involved.
param([Parameter(Mandatory)][string]$Device,
      [ValidatePattern('^cache-lab-[a-f0-9]{32}$')][string]$CandidateWork)
$ErrorActionPreference='Stop'
$PSNativeCommandUseErrorActionPreference=$true
Push-Location "$PSScriptRoot/../.."
try{
    . ./env.ps1
    if($CandidateWork){
        $lib="out/$CandidateWork/lib/arm64-v8a"
        $define='-DRD_SHORT_COMPARE'
        $apk='out/MC2-Runner-v0.8.1-short.apk'
        if((Get-FileHash $apk).Hash -ne (Get-FileHash "out/$CandidateWork/runner.apk").Hash){throw 'Wrong short candidate'}
        $zip=[IO.Compression.ZipFile]::OpenRead((Resolve-Path $apk))
        try{
            $stream=$zip.GetEntry('lib/arm64-v8a/libretro_cpu.so').Open()
            try{
                if((Get-FileHash -InputStream $stream).Hash -ne (Get-FileHash "$lib/libretro_cpu.so").Hash){throw 'Different candidate CPU'}
            }finally{$stream.Dispose()}
        }finally{$zip.Dispose()}
    }else{
        & ./native/rd/build-warm.ps1 -CompareProbe
        $lib='out/rd-warm/arm64-compare'
        $define='-DRD_COMPARE_PROBE'
    }
    $work=(New-Item -ItemType Directory -Path ('out/compare-'+[guid]::NewGuid().ToString('N'))).FullName
    & "$llvm/clang++.exe" --target=aarch64-linux-android29 -static-libstdc++ '-Wl,-z,max-page-size=16384' -std=c++20 -O3 -Inative/rd $define -Wall -Wextra -Werror tests/native/compare.cpp "-L$lib" -lretro_cpu -o "$work/compare-arm64"
    $dst='/data/local/tmp/rd-compare-'+[guid]::NewGuid().ToString('N')
    function Assert-ComparePhone {
        if((& adb -s $Device shell getprop ro.product.model) -ne 'M610BB'){throw 'Wrong test device'}
        if(& adb -s $Device shell "ls -d /data/local/tmp/rd-* 2>/dev/null | grep -v -x '$dst' || true"){throw 'Another device test active'}
        if(& adb -s $Device shell "dumpsys activity activities | grep -E 'topResumedActivity|mResumedActivity' | grep local.mc2.runner || true"){throw 'Runner foreground'}
        $path=(& adb -s $Device shell pm path local.mc2.runner) -replace '^package:',''
        if($path -notmatch '^/data/app/[\w~./+=-]+/base.apk$' -or
           ((& adb -s $Device shell sha256sum $path) -split ' ')[0] -ne '29C1D464189ABF791A7386E4B32B5D53D7B68BF7DDCD99FC6FC9716244FCD2CA'){throw 'Installed baseline changed'}
    }
    if($CandidateWork){Assert-ComparePhone}
    & adb -s $Device shell mkdir -m 700 $dst
    try{
        & adb -s $Device push "$work/compare-arm64" "$dst/compare"
        & adb -s $Device push "$lib/libretro_cpu.so" "$dst/libretro_cpu.so"
        & adb -s $Device shell chmod 700 "$dst/compare"
        if($CandidateWork){Assert-ComparePhone}
        & adb -s $Device shell "LD_LIBRARY_PATH=$dst $dst/compare"
    }finally{
        & adb -s $Device shell rm -f "$dst/compare" "$dst/libretro_cpu.so"
        & adb -s $Device shell rmdir $dst
    }
    if($CandidateWork){Assert-ComparePhone}
}finally{Pop-Location}
