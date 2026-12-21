#requires -Version 7.0
# Desktop research only. Run after build-preview.ps1 with a disposable oilrig seed.
param([Parameter(Mandatory)][string]$ProfileDir,[switch]$Sight,[switch]$Sight553,[switch]$M16,[switch]$Rail,[switch]$Finish,[switch]$Body,[switch]$Wear)
if($Wear){$Body=$true}
if($Body){$Finish=$true}
if($Finish){$Rail=$true}
if($Rail){$M16=$true}
if($M16){$Sight553=$true}
if($Sight553){$Sight=$true}
$ErrorActionPreference='Stop'
$PSNativeCommandUseErrorActionPreference=$true
$seed=(Resolve-Path -LiteralPath $ProfileDir).Path
$vars='PATH','TEMP','TMP','RD_TEST_PROFILE','RD_RATE_TEST','RD_TEST_SIZE','RD_TEST_SCALE','RD_TEXTURE_PACK','RD_STUDY_MODE','RD_TRACE_AUDIO','RD_SIGHT_RGB','RD_M16_DETAIL'
$vars+='RD_FINISH_PANEL','RD_PALM_MASK','RD_CUFF_MASK'
$prior=@{}
foreach($key in $vars){$prior[$key]=[Environment]::GetEnvironmentVariable($key)}
Push-Location "$PSScriptRoot/../.."
try {
    $qa=(New-Item -ItemType Directory -Path ('out/texture-study-'+[guid]::NewGuid().ToString('N'))).FullName
    Write-Host "Study directory $qa"
    $env:TEMP=$env:TMP=$qa
    if($Body){
        $env:RD_PALM_MASK="$qa/palm.mask"
        if($Wear){
            $env:RD_CUFF_MASK="$qa/cuff.mask"
            python tests/native/a01/m16/glove-mask.py $env:RD_PALM_MASK $env:RD_CUFF_MASK
        }else{python tests/native/a01/m16/glove-mask.py $env:RD_PALM_MASK}
    }
    if($M16){
        $env:RD_M16_DETAIL="$qa/detail.bin"
        java tests/native/a01/m16/Guide.java "$qa"
        java tests/native/a01/m16/Material.java "$qa" tests/native/a01/m16/surfaces.png
    }
    $bin="$pwd/.tools/llvm-mingw-20261215-ucrt-x86_64/bin"
    $angle=Get-ChildItem "$env:LOCALAPPDATA/Programs/Microsoft VS Code/*/libEGL.dll" |
        Where-Object {Test-Path "$($_.DirectoryName)/libGLESv2.dll"} |
        Sort-Object LastWriteTime -Descending | Select-Object -First 1 -ExpandProperty DirectoryName
    if(!$angle){throw 'Missing ANGLE'}
    $env:PATH="$bin;$angle;$env:PATH"
    $lab='out/rd-preview'
    $src='.tools/reference/dynarmic'
    $libs='src/dynarmic/libdynarmic.a','externals/mcl/src/libmcl.a','externals/fmt/libfmt.a','externals/zydis/libZydis.a','externals/zydis/zycore/libZycore.a'
    $hostLibs=$libs | ForEach-Object {"out/dyn-host/$_"}
    $opts=@('-std=c++20','-O3',"-I$src/src","-I$src/externals/mcl/include",'-Inative/rd','-Inative/preview','-Itests/native',"-I$lab/include",'-static')
    if($M16){
        # Instrument only this build's private upload path. Leave native/preview intact.
        $header=Get-Content native/preview/texture_pack.h -Raw
        $call='glGenerateMipmap(GL_TEXTURE_2D);'
        if($header.Split($call,[StringSplitOptions]::None).Length -ne 2){throw 'Check mip generation hook'}
        $header=$header.Replace('class TexturePack {','class TexturePack { public: bool finish=false,body=false,palm=false,wear=false,cuff=false; private: uint8_t m16Mean[4]{}; std::vector<uint8_t> railPatch; body_study::Sheet bodySheet;')
        # Add the close-up relief only after mip generation. Keep lower levels identical.
        $overrides=@'
        if(slot.side==1024 && palm)std::fprintf(stderr,"study palmUpload=1024 mipmapped\n");
        if(slot.side==2048){
            glTexSubImage2D(GL_TEXTURE_2D,11,0,0,1,1,GL_RGBA,GL_UNSIGNED_BYTE,m16Mean);
            if(finish)finish_study::upload();
            if(body)bodySheet.upload();
            if(!railPatch.empty()){
                using namespace rail_study;
                glTexSubImage2D(GL_TEXTURE_2D,0,x0*2,y0*2,width,height,GL_RGBA,GL_UNSIGNED_BYTE,railPatch.data());
                std::fprintf(stderr,"study railUpload=%dx%d level=0\n",width,height);
            }
        }
'@
        $header.Replace($call,$call+$overrides) |
            Set-Content "$qa/m16-pack.h" -Encoding utf8
        $opts+=@('-DRD_M16_STUDY',"-I$qa")
    }
    & "$bin/clang++.exe" @opts tests/native/texture-study-test.cpp -o "$qa/check.exe"
    if($Body){& "$qa/check.exe" "$qa/coverage.bin"}else{& "$qa/check.exe"}
    $renderer=Get-Content native/preview/renderer.cpp -Raw
    if($Finish){
        $draw='glDrawElements(a[0],n,a[2],indices);'
        if($renderer.Split($draw,[StringSplitOptions]::None).Length -ne 2){throw 'Check draw hook'}
        $renderer=$renderer.Replace($draw,'if(changed && textures.finish && n==1155)finish_study::draw(*this,a,indices);else '+$draw)
    }
    if(([regex]::Matches($renderer,'TexturePack textures;')).Count -ne 1){throw 'Check the renderer texture hook'}
    $renderer.Replace('#include "texture_pack.h"','#include "texture-study.h"').Replace('TexturePack textures;','TexturePackProbe textures;') |
        Set-Content "$qa/renderer.cpp" -Encoding utf8
    & "$bin/clang++.exe" @opts tests/native/frame.cpp "$qa/renderer.cpp" native/preview/audio.cpp "$lab/libpreview.a" out/dyn-host/rd.o @hostLibs "$lab/libEGL.a" "$lab/libGLESv2.a" -luser32 -lws2_32 -luserenv -lbcrypt -lntdll -ldbghelp -lsynchronization -o "$qa/study.exe"
    $env:RD_TEST_SCALE='1'
    $env:RD_TRACE_AUDIO='1'
    $env:RD_RATE_TEST='60'
    $scenes='rifle','pistol'
    if($Sight){
        $env:RD_SIGHT_RGB="$qa/bezel.rgb"
        $art=if($Sight553){'bezel-553.png'}else{'bezel.png'}
        if($Finish){
            $env:RD_FINISH_PANEL="$qa/panel.rgb"
            java tests/native/ai-sight/Sight.java "tests/native/ai-sight/$art" $env:RD_SIGHT_RGB $env:RD_FINISH_PANEL
        }else{
            java tests/native/ai-sight/Sight.java "tests/native/ai-sight/$art" $env:RD_SIGHT_RGB
        }
        $scenes='rifle','burst','pistol'
    }
    foreach($scene in $scenes){
        $pistol=$scene -eq 'pistol'
        $env:RD_TEST_SIZE=if($pistol){'800x480'}else{'3840x2160'}
        $frames=if($pistol -and $M16){2375}elseif($pistol){2451}elseif($scene -eq 'burst'){4020}else{3900}
        $scenario=if($pistol){2}else{4}
        $cases=if($pistol){'base','sharp4'}else{'base','edge2','cubic','sharp2','sharp4'}
        if($Sight){
            $cases=switch($scene){
                'rifle' {'base','sharp4','sight4'}
                'burst' {'sharp4','sight4'}
                'pistol' {'base','sight4'}
            }
        }
        if($M16){
            $cases=if($pistol){'base','material2'}else{'sharp2','panel2','material2'}
        }
        if($Rail){
            $cases=if($pistol){'base','rail2'}else{'material2','rail2'}
        }
        if($Finish){
            $cases=if($pistol){'base','finish2'}elseif($scene -eq 'rifle'){'material2','rail2','finish2'}else{'rail2','finish2'}
        }
        if($Body){
            $cases=if($pistol){'base','palm2'}else{'finish2','body2','palm2'}
        }
        if($Wear){
            $cases=if($pistol){'base','cuff2'}else{'palm2','wear2','cuff2'}
        }
        foreach($case in $cases){
            $stem="$qa/$scene-$case"
            $env:RD_TEST_PROFILE=(New-Item -ItemType Directory -Path "$stem-profile").FullName
            if(!$pistol){Copy-Item "$seed/slot[0-3]" $env:RD_TEST_PROFILE}
            $env:RD_STUDY_MODE=$case
            $env:RD_TEXTURE_PACK=if($case -ne 'base'){"$stem.tmp"}
            $timer=[Diagnostics.Stopwatch]::StartNew()
            & "$qa/study.exe" out/rd-lab/game.so "$lab/sample.bin" $frames "$stem.bin" 155 $scenario *> "$stem.log"
            $lines=Get-Content "$stem.log"
            $lines | Where-Object {$_ -match '^(study |tex |PASS GLES2|oilMs )'}
            Write-Host "$scene $case $($timer.ElapsedMilliseconds) ms"
            if(!($lines -match "^PASS GLES2 frames=$frames ") -or (Test-Path "$stem.tmp")){throw "Replay or scratch cleanup failed in $stem"}
            if(!$pistol -and !($lines -match '^oilMs voice=\d+ reload=\d+ line6=\d+')){throw "Oilrig not reached in $stem"}
            if($case -eq 'base'){continue}
            if($case -in 'wear2','cuff2' -and !$pistol){
                foreach($tag in 'finish=6 levels=5','body=5 levels=5','remap=189 unchanged=196','palmUpload=1024 mipmapped'){
                    if(!($lines -match "^study $tag")){throw "Missing $tag in $stem"}
                }
                if(($case -eq 'cuff2') -ne [bool]($lines -match '^study cuff=[1-9]\d* protected=197')){throw 'unexpected cuff selection'}
            }
            if($case -in 'body2','palm2' -and !$pistol){
                foreach($tag in 'finish=6 levels=5','body=4 levels=5','remap=163 unchanged=222','railUpload=310x36 level=0'){
                    if(!($lines -match "^study $tag")){throw "Missing $tag"}
                }
                if(($case -eq 'palm2') -ne [bool]($lines -match '^study palmUpload=1024 mipmapped')){throw 'unexpected hand selection'}
            }
            if($case -eq 'finish2' -and !$pistol){
                foreach($tag in 'finish=6 levels=5','remap=88 unchanged=297','railUpload=310x36 level=0','sight=112x166 alpha=preserved'){
                    if(!($lines -match "^study $tag")){throw "Missing $tag"}
                }
            }
            if($case -in 'rail2','material2','panel2' -and !($lines -match '^study sight=112x166 alpha=preserved')){throw 'Missing 2x panel'}
            if($case -in 'rail2','material2' -and !($lines -match '^study detail=[1-9]\d* alpha=preserved')){throw 'Missing M16 material'}
            if($case -eq 'rail2' -and !($lines -match '^study rail=[1-9]\d*')){throw 'Missing rail layer'}
            if($case -eq 'rail2' -and !$pistol -and !($lines -match '^study railUpload=.* level=0')){throw 'Missing rail upload'}
            $scale=if($case -in 'sharp4','sight4'){4}else{2}
            if($case -eq 'sight4' -and !($lines -match '^study sight=224x332 alpha=preserved')){throw 'Missing sight overlay'}
            $expected=if($pistol){'^tex .*hits=0 fallback=0 uploadUs=0 m16Draws=0 armsDraws=0 weaponKept=[1-9]'}
                else{"^tex m16=$($scale)x arms=2x hits=2 fallback=0 .*m16Draws=[1-9]\d* armsDraws=[1-9]\d* weaponKept=[1-9]"}
            if(!($lines -match $expected)){throw "Unexpected mesh selection in $stem"}
        }
    }
    $testPack=if($Wear){'cuff2'}elseif($Body){'palm2'}elseif($Finish){'finish2'}elseif($Rail){'rail2'}elseif($M16){'material2'}elseif($Sight){'sight4'}else{'sharp4'}
    if((Get-FileHash "$qa/pistol-base.bin").Hash -ne (Get-FileHash "$qa/pistol-$testPack.bin").Hash){throw 'Pistol changed'}
    Write-Host 'PASS shared pistol atlas unchanged'
    if($Wear){
        java '-Djava.awt.headless=true' tests/native/a01/m16/BodyCompare.java "$qa" --wear
        Copy-Item tests/native/a01/m16/wear.html "$qa/index.html"
    }elseif($Body){
        java '-Djava.awt.headless=true' tests/native/a01/m16/BodyCompare.java "$qa"
        Copy-Item tests/native/a01/m16/body.html "$qa/index.html"
    }elseif($Finish){
        java '-Djava.awt.headless=true' tests/native/a01/m16/FinishCompare.java "$qa"
        Copy-Item tests/native/a01/m16/finish.html "$qa/index.html"
    }elseif($Rail){
        java '-Djava.awt.headless=true' tests/native/a01/m16/RailCompare.java "$qa"
        Copy-Item tests/native/a01/m16/rail.html "$qa/index.html"
    }elseif($M16){
        java '-Djava.awt.headless=true' tests/native/a01/m16/Compare.java "$qa"
        Copy-Item tests/native/a01/m16/index.html "$qa/index.html"
    }elseif($Sight){
        if($Sight553){Copy-Item tests/native/ai-sight/index.html "$qa/index.html"}
        java '-Djava.awt.headless=true' tests/native/ai-sight/SightComparison.java "$qa"
        if(!$Sight553){Copy-Item tests/native/ai-sight/index-v1.html "$qa/index.html"}
    }else{
        java '-Djava.awt.headless=true' tests/native/TextureComparison.java "$qa"
        Copy-Item tests/native/texture-study.html "$qa/index.html"
    }
} finally {
    foreach($key in $vars){[Environment]::SetEnvironmentVariable($key,$prior[$key])}
    Pop-Location
}
