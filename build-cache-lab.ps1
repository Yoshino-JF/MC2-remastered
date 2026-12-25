#requires -Version 7.0
# Assemble the optional arm64 build from the frozen playable runner and the lab backend.
param([switch]$Preview,[switch]$LoadProbe,[switch]$ProbeDivide,[switch]$GlyphProbe,[ValidateSet('off','control','fast','replay','live')][string]$CompareMode='off',
      [ValidateSet('off','short','fallback')][string]$Candidate='off',[switch]$WindowCheck,[switch]$WindowControls,[switch]$TouchPreview,[switch]$Economy,[switch]$Janfors,[switch]$DirectBoot)
if($DirectBoot -and !$Janfors){throw 'DirectBoot requires the Janfors opening build'}
if($Janfors -and !$Economy){throw 'Janfors requires the economy candidate'}
if($Economy -and !$TouchPreview){throw 'Economy needs the direct TouchPreview build'}
if($TouchPreview -and ($WindowCheck -or $Candidate -ne 'short')){throw 'TouchPreview needs a standalone short candidate'}
if($WindowControls -and (!$WindowCheck -or $Candidate -ne 'short')){throw 'WindowControls requires the private short window check'}
$isCandidate=$Candidate -ne 'off'
if($WindowCheck -and !$isCandidate){throw 'WindowCheck requires a candidate'}
if($isCandidate -and (!$Preview -or $LoadProbe -or $GlyphProbe -or $ProbeDivide -or $CompareMode -ne 'off')){throw 'Candidate requires Preview without probes'}
if($CompareMode -ne 'off' -and (!$LoadProbe -or $ProbeDivide -or $GlyphProbe)){throw 'Use CompareMode separately with Preview and LoadProbe'}
if($GlyphProbe -and (!$LoadProbe -or $ProbeDivide)){throw 'Use GlyphProbe only with Preview and LoadProbe'}
if($ProbeDivide -and !$LoadProbe){throw 'ProbeDivide requires LoadProbe'}
if($LoadProbe -and !$Preview){throw 'LoadProbe requires Preview'}
$ErrorActionPreference='Stop'
$PSNativeCommandUseErrorActionPreference=$true
Push-Location $PSScriptRoot
try{
    . .\env.ps1
    $base='out/MC2-Runner-v0.4.7-layout.apk'
    if((Get-FileHash $base).Hash -ne 'AD169E6B49699035ACAA8EB164C233FD4F1A0309D320770F58FD18D484562C6E'){throw 'Expected the verified 0.4.7 runner'}
    $work=(New-Item -ItemType Directory -Path ('out/cache-lab-'+[guid]::NewGuid().ToString('N'))).FullName
    $null=New-Item -ItemType Directory "$work/classes","$work/dex","$work/lib/arm64-v8a"
    [IO.Compression.ZipFile]::ExtractToDirectory("$pwd/$base","$work/base")
    $assets="$work/base/assets"
    $version=if($Preview){'0.8.0'}else{'0.4.8'}
    $code=if($Preview){'44'}else{'12'}
    # Same package, signer and versionCode so rollback does not require a downgrade.
    if($isCandidate){$version='0.8.1';$code='45';$Candidate=$Candidate.ToLowerInvariant()}
    if($WindowCheck){$version='0.8.1-window';$code='44'}
    if($TouchPreview){$version='0.8.4-touch';$code='44'}
    if($Economy){$version='0.8.5-quality'}
    if($Janfors){
        $version=if($DirectBoot){'0.8.8-player'}else{'0.8.7-opening'}
        $intro='art/concepts/Rei/ident-v3/Janfors/Janfors-presents-dark.mp4'
        $introHash='2A555CB47713A09B22B73FD06A27F9C33C73389AE3820FAAA78D092FE677E052'
        if((Get-FileHash -LiteralPath $intro).Hash -ne $introHash){throw 'Expected approved V3 Janfors Presents (dark)'}
    }
    $manifest=[IO.File]::ReadAllText("$pwd/app/AndroidManifest.xml").Replace('versionCode="11"',('versionCode="'+$code+'"')).Replace('versionName="0.4.7"',('versionName="'+$version+'"'))
    if($DirectBoot){$manifest=$manifest.Replace('黑色飞马 · 本地启动器','黑色飞马')}
    $activity='<activity android:name="local.retrodroid.lab.Lab" android:exported="false" android:screenOrientation="sensorLandscape" android:configChanges="orientation|screenSize|smallestScreenSize|keyboardHidden|uiMode" />'
    if($Preview){
        # Keep the old cache origin and verified importer. No web game engine, worker or lab route.
        $sources=@('native/preview/Runner.java','native/lab/CachedLibrary.java','out/rd-preview/PreviewPlan.java')
        $sources+=@('Preview','PreviewInput','PreviewBridge','LiveMenu','StudioIntro','OpeningCache','MenuInput','RenderMode','TexturePack','TextureMenu','Warmup') | ForEach-Object {"native/preview/$_.java"}
        if(!$WindowCheck -and !$DirectBoot){$activity=(@('Preview','LiveMenu','TextureMenu') | ForEach-Object {$activity.Replace('.lab.Lab"',('.lab.'+$_+'"'))}) -join ''}
        $importer="$assets/local-game.js"
        $assets=(New-Item -ItemType Directory "$work/launcher").FullName
        if($WindowCheck){
            Copy-Item tests/native/window-check.html "$assets/index.html"
        }elseif($DirectBoot){
            $activity=$activity.Replace('.lab.Lab"','.lab.LiveMenu"')
            Copy-Item $importer,out/rd-preview/ranges.js $assets
            Copy-Item app/web/player.html "$assets/index.html"
            Copy-Item app/web/player.js "$assets/native-launch.js"
            $frame=Get-Content app/web/native-frame.js -Raw
            [IO.File]::WriteAllText("$assets/native-frame.js",$frame.Substring(0,$frame.IndexOf('export function setupPreview(')))
        }else{
            Copy-Item $importer,app/web/native-frame.js,app/web/native-launch.js,out/rd-preview/ranges.js $assets
            Copy-Item app/web/native-launch.html "$assets/index.html"
        }
        $cache=[IO.File]::ReadAllText("$pwd/app/web/cache-lab.js")
        [IO.File]::WriteAllText("$assets/cache-lab.js",$cache.Substring(0,$cache.IndexOf('export function setupLab(')))
        if($isCandidate){
            if($WindowCheck -or $DirectBoot){
                # UI-only build. Pin both native libraries to the exact tested APK.
                if($DirectBoot){
                    $binaryBase="$pwd/out/MC2-Runner-v0.8.7-opening.apk"
                    if((Get-FileHash $binaryBase).Hash -ne '016A879CBD9600BC05E35D40A8456F41B9F54C2DA311418E7623002F7BB35477'){throw 'Expected the verified 0.8.7 opening package'}
                }else{
                    py -B tests/native/candidate-audit.py
                    $binaryBase="$pwd/out/MC2-Runner-v0.8.1-$Candidate.apk"
                }
                $candidateZip=[IO.Compression.ZipFile]::OpenRead($binaryBase)
                try{
                    foreach($name in 'libretro_cpu.so','libretro_preview.so'){
                        $entry=$candidateZip.GetEntry("lib/arm64-v8a/$name")
                        [IO.Compression.ZipFileExtensions]::ExtractToFile($entry,"$work/lib/arm64-v8a/$name")
                    }
                }finally{$candidateZip.Dispose()}
            }else{
                & ./native/preview/build-candidate.ps1 -Workspace (Split-Path $work -Leaf) -ShortCompare:($Candidate -eq 'short') -TouchPreview:$TouchPreview -Economy:$Economy
            }
            foreach($file in 'native/preview/LiveMenu.java',"$assets/index.html"){
                $content=Get-Content $file -Raw
                if([regex]::Matches($content,'0\.8\.0').Count -ne 1){throw "Version anchor changed in $file"}
                $label=if($file -like '*.java'){"$version [$Candidate]"}else{$version}
                $dest=if($file -like '*.java'){"$work/LiveMenu.java"}else{$file}
                [IO.File]::WriteAllText($dest,$content.Replace('0.8.0',$label))
            }
            $sources=$sources -replace '^native/preview/LiveMenu.java$',"$work/LiveMenu.java"
            if($TouchPreview){
                if($Economy){
                    $menu=Get-Content native/preview/TextureMenu.java -Raw
                    if(!$menu.Contains('static final boolean ECONOMY=false;')){throw 'Missing texture mode gate'}
                    [IO.File]::WriteAllText("$work/TextureMenu.java",$menu.Replace('ECONOMY=false;','ECONOMY=true;'))
                    $sources=$sources -replace '^native/preview/TextureMenu.java$',"$work/TextureMenu.java"
                }
                $live=Get-Content "$work/LiveMenu.java" -Raw
                if($Janfors){
                    if(!$live.Contains('boolean SHOW_INTRO=false;')){throw 'Intro gate changed'}
                    $live=$live.Replace('boolean SHOW_INTRO=false;','boolean SHOW_INTRO=true;')
                    Copy-Item -LiteralPath $intro -Destination "$assets/janfors-presents.mp4"
                }
                $live=$live.Replace('String textureFile);','String textureFile,int controls);').Replace('TextureMenu.path(this));','TextureMenu.path(this),5);')
                # Only the legacy TouchPreview JNI bridge uses the seven-button editor.
                $touchBridge=@'
private long buttonSizes(){return prefs.getLong("controlSizes",prefs.getInt("buttonSizes",0));}
    private void saveButtonSizes(long value){prefs.edit().putLong("controlSizes",value).apply();}
    private void controlBounds(long weapon,long stick){input.controlBounds(weapon,stick);}
    private long nextFrame(int completed,int drop,long swapNs,boolean weapon){input.weaponGesture(weapon);
'@
                $live=$live.Replace('private long nextFrame(int completed,int drop,long swapNs){',$touchBridge)
                foreach($marker in 'int controls);','TextureMenu.path(this),5);','input.weaponGesture(weapon)'){
                    if(!$live.Contains($marker)){throw "Touch bridge mismatch $marker"}
                }
                if($DirectBoot){
                    if(!$live.Contains('boolean PLAYER=false;')){throw 'Missing player gate'}
                    $live=$live.Replace('boolean PLAYER=false;','boolean PLAYER=true;')
                }
                [IO.File]::WriteAllText("$work/LiveMenu.java",$live)
                $html=[IO.File]::ReadAllText("$assets/index.html")
                [IO.File]::WriteAllText("$assets/index.html",$html.Replace('游戏中按返回键可复制日志或切换 HUD','暂停 → 选项 → 控制 → 自定义，点按键后拖动缩放条'))
            }
            if($WindowCheck){
                . ./tests/native/window-check.ps1
                if($WindowControls){. ./tests/native/window-controls.ps1}
            }
        }elseif($LoadProbe){
            & ./tests/native/load-probe.ps1 -Work $work -ProbeDivide:$ProbeDivide -CompareMode $CompareMode
            $sources=$sources -replace '^native/preview/LiveMenu.java$',"$work/LiveMenu.java"
            Copy-Item "$work/libretro_preview.so" "$work/lib/arm64-v8a"
        }else{Copy-Item out/rd-preview/libretro_preview.so "$work/lib/arm64-v8a"}
    }else{
        $sources=@('app/LanPipe.java','native/lab/Lab.java','native/lab/CachedLibrary.java','native/lab/CacheBridge.java',"$work/Runner.java")
        $runner=[IO.File]::ReadAllText("$pwd/app/Runner.java")
        $anchor='browser.addJavascriptInterface(new Diagnostics(),"Mc2Report");'
        if(!$runner.Contains($anchor)){throw 'Runner bridge changed'}
        $runner=$runner.Replace($anchor,$anchor+' browser.addJavascriptInterface(new local.retrodroid.lab.CacheBridge(this),"RetroLab");')
        [IO.File]::WriteAllText("$work/Runner.java",$runner.Replace('MC2 Runner 0.4.7',"MC2 Runner $version"))
        $html=[IO.File]::ReadAllText("$assets/index.html")
        $anchor='<button type="button" id="last-report"'
        if(!$html.Contains($anchor)){throw 'Missing diagnostic control'}
        $html=$html.Replace($anchor,'<button type="button" id="rd-lab" hidden>原生自检</button> '+$anchor)
        $html=$html.Replace('#last-report,#stall-report{','#rd-lab,#last-report,#stall-report{').Replace('#setup #last-report{','#setup #rd-lab,#setup #last-report{')
        [IO.File]::WriteAllText("$assets/index.html",$html)
        [IO.File]::AppendAllText("$assets/main.js",[Environment]::NewLine+'import {setupLab} from "./cache-lab.js"; setupLab();')
        Copy-Item app/web/cache-lab.js $assets
        Copy-Item out/rd-lab/libretro_lab.so "$work/lib/arm64-v8a"
    }
    [IO.File]::WriteAllText("$work/AndroidManifest.xml",$manifest.Replace('</application>',$activity+'</application>'))
    if($Preview -and !$isCandidate){
        if($CompareMode -notin 'fast','replay','live'){& ./native/rd/build-warm.ps1 -GlyphProbe:$GlyphProbe}
        $cpuDir=if($GlyphProbe){'arm64-glyph'}elseif($CompareMode -in 'fast','replay','live'){'arm64-compare'}else{'arm64'}
        Copy-Item "out/rd-warm/$cpuDir/libretro_cpu.so" "$work/lib/arm64-v8a"
    }elseif(!$Preview){Copy-Item out/dynarmic-arm64/libretro_cpu.so "$work/lib/arm64-v8a"}
    javac '-J-Duser.language=en' --release 17 -encoding UTF-8 -classpath $androidJar -d "$work/classes" @sources
    jar --create --file "$work/runner.jar" -C "$work/classes" .
    & "$buildTools/d8.bat" --min-api 29 --lib $androidJar --output "$work/dex" "$work/runner.jar"
    $uncompressed=if($Janfors){@('-0','mp4')}else{@()}
    & "$buildTools/aapt2.exe" link -I $androidJar --manifest "$work/AndroidManifest.xml" -A $assets @uncompressed -o "$work/base.apk"
    jar --update --file "$work/base.apk" -C "$work/dex" classes.dex -C $work lib
    & "$buildTools/zipalign.exe" -P 16 4 "$work/base.apk" "$work/aligned.apk"
    $apk="$work/runner.apk"
    & "$buildTools/apksigner.bat" sign --ks .tools/runner-debug.jks --ks-pass pass:android --out $apk "$work/aligned.apk"
    function Get-RunnerCert([string]$file){
        $cert=& "$buildTools/apksigner.bat" verify --print-certs $file
        $line=@($cert -match 'certificate SHA-256 digest: [0-9a-f]{64}$')
        if($line.Count -ne 1){throw 'Unexpected APK signer count'}
        return ($line[0] -split ' ')[-1]
    }
    $previous=@($base,'out/MC2-Runner-v0.4.6-pacing.apk')
    if($Preview){$previous+=@('out/MC2-Runner-v0.4.8-cache.apk','out/MC2-Runner-v0.4.9-preview.apk','out/MC2-Runner-v0.5.0-menu.apk','out/MC2-Runner-v0.5.1-campaign.apk','out/MC2-Runner-v0.5.2-campaign.apk','out/MC2-Runner-v0.5.3-touch.apk')}
    if($Preview){$previous+=@('out/MC2-Runner-v0.5.5-save-audio.apk','out/MC2-Runner-v0.5.6-hd.apk','out/MC2-Runner-v0.5.7-uhd.apk','out/MC2-Runner-v0.5.8-hfr.apk')}
    if($Preview){$previous+=@('out/MC2-Runner-v0.5.9-90fps.apk','out/MC2-Runner-v0.6.0-textures.apk','out/MC2-Runner-v0.6.1-native.apk','out/MC2-Runner-v0.6.2-native.apk')}
    if($Preview){$previous+=@('out/MC2-Runner-v0.6.3-native.apk','out/MC2-Runner-v0.6.4-native.apk','out/MC2-Runner-v0.6.5-native.apk','out/MC2-Runner-v0.6.6-native.apk')}
    if($Preview){$previous+=@('out/MC2-Runner-v0.6.7-native.apk','out/MC2-Runner-v0.6.8-native.apk','out/MC2-Runner-v0.6.9-native.apk')}
    if($Preview){$previous+='out/MC2-Runner-v0.6.10-native.apk'}
    if($Preview){$previous+='out/MC2-Runner-v0.6.11-native.apk'}
    if($Preview){$previous+='out/MC2-Runner-v0.6.12-native.apk'}
    if($Preview){$previous+='out/MC2-Runner-v0.6.13-native.apk'}
    if($Preview){$previous+='out/MC2-Runner-v0.6.14-native.apk'}
    if($Preview){$previous+='out/MC2-Runner-v0.6.15-native.apk'}
    if($Preview){$previous+='out/MC2-Runner-v0.6.16-native.apk'}
    if($Preview){$previous+='out/MC2-Runner-v0.6.17-native.apk'}
    if($Preview){$previous+='out/MC2-Runner-v0.7.0-native.apk'}
    if($Preview){$previous+='out/MC2-Runner-v0.7.1-native.apk'}
    if($isCandidate){$previous+='out/MC2-Runner-v0.8.0-native.apk'}
    # During window iteration only the installed baseline and the matching
    # candidate matter. Keep the complete history check on distributable builds.
    if($WindowCheck){$previous=@('out/MC2-Runner-v0.8.0-native.apk',"out/MC2-Runner-v0.8.1-$Candidate.apk")}
    $currentCert=Get-RunnerCert $apk
    foreach($prev in $previous){
        if((Get-RunnerCert $prev) -ne $currentCert){throw 'Not update-compatible'}
    }
    Assert-Mc2Manifest $apk
    if($DirectBoot){
        $entries=& "$buildTools/aapt.exe" dump xmltree $apk AndroidManifest.xml | Select-String 'local\.retrodroid\.lab\.'
        if(@($entries).Count -ne 1 -or $entries.Line -notmatch 'LiveMenu'){throw 'Unexpected player activity list'}
    }
    $info=& "$buildTools/aapt.exe" dump badging $apk
    if(!($info -match "versionCode='$code' versionName='$version'")){throw 'Version did not advance'}
    $z=[IO.Compression.ZipFile]::OpenRead($apk)
    try{
        $bins=@($z.Entries.FullName | Where-Object {$_ -match '\.(apk|zip|so|pak|obb|mp4|ogg)$'} | Sort-Object)
        $expected='lib/arm64-v8a/libretro_cpu.so,lib/arm64-v8a/libretro_lab.so'
        if($Preview){
            $expected='lib/arm64-v8a/libretro_cpu.so,lib/arm64-v8a/libretro_preview.so'
            if($Janfors){
                $expected='assets/janfors-presents.mp4,'+$expected
                $clip=$z.GetEntry('assets/janfors-presents.mp4')
                if(!$clip -or $clip.CompressedLength -ne $clip.Length){throw 'Intro must be uncompressed for openFd'}
                $stream=$clip.Open()
                try{if((Get-FileHash -InputStream $stream).Hash -ne $introHash){throw 'Wrong intro packaged'}}finally{$stream.Dispose()}
            }
            if($z.Entries.FullName -match '\.wasm$|assets/(main|worker|sw|bot)\.js$'){throw 'Legacy runtime in native package'}
        }
        if(($bins -join ',') -ne $expected -or ($z.Entries.FullName -match 'sample\.bin|game\.so|replay\.txt')){throw 'Unexpected APK payload'}
    }finally{$z.Dispose()}
    $output=if($Preview){"out/MC2-Runner-v$version-native.apk"}else{'out/MC2-Runner-v0.4.8-cache.apk'}
    if($LoadProbe){$output="out/MC2-Runner-v$version-load-probe.apk"}
    if($isCandidate){$output="out/MC2-Runner-v$version-$Candidate.apk"}
    if($WindowCheck){$output="$work/window-check-$Candidate.apk"}
    if($TouchPreview){$output="$work/MC2-Runner-v$version.apk"}
    if($CompareMode -ne 'off'){$output="out/MC2-Runner-v$version-compare-$CompareMode.apk"}
    if($GlyphProbe){$output="out/MC2-Runner-v$version-glyph-probe.apk"}
    if($ProbeDivide){$output="out/MC2-Runner-v$version-divide-probe.apk"}
    Copy-Item $apk $output -Force
    Write-Host "PASS $version signing continuity, manifest and payload"
    Get-FileHash $output | Format-List Path,Hash
}finally{Pop-Location}
