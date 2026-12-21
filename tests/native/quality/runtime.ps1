#requires -Version 7.0
# Android shell-only ARM64 replay. Never use the installed runner or its profiles.
param([Parameter(Mandatory)][string]$Serial,
      [ValidateSet('menu','prison','oil','burst')][string[]]$Scenes=@('menu'),
      [switch]$BuildOnly,[switch]$ControlOnly,[switch]$Sequence,[switch]$IsolateAA=$true,
      [switch]$Temporal,[switch]$Original,[string]$VerifyOriginal,[switch]$TextureCache,
      [switch]$Effects,[switch]$GpuWait,[ValidateSet(0,256,512,1024,2048,4096)][int]$UploadKiB=0,
      [ValidateSet('base','af2','af4','filter','aa','both','copy','draw','lite','fx')][string[]]$Modes=@('base','filter','aa','both'))
$ErrorActionPreference='Stop'
$PSNativeCommandUseErrorActionPreference=$true
if($GpuWait -and !$Effects){throw 'GpuWait requires -Effects'}
if($UploadKiB -and !$TextureCache){throw 'UploadKiB requires -TextureCache'}
if($Effects){
    if(!$IsolateAA -or $Temporal){throw 'Effects requires isolated sequence without temporal strips'}
    $Sequence=$true
    if(!$PSBoundParameters.ContainsKey('Modes')){$Modes=@('base','aa','lite','fx')}
    if($Modes | Where-Object {$_ -notin 'base','aa','lite','fx'}){throw 'Invalid effects mode'}
}elseif('lite' -in $Modes -or 'fx' -in $Modes){throw 'Use -Effects for fx and lite'}
if($TextureCache){
    if($Original -or $Sequence -or $Temporal -or $ControlOnly -or $VerifyOriginal){throw 'TextureCache is an independent replay'}
    if(!$PSBoundParameters.ContainsKey('Scenes')){$Scenes=@('oil','menu','prison')}
}
if($Temporal){
    $Sequence=$true
    if(!$PSBoundParameters.ContainsKey('Modes')){$Modes=@('base','af4','af2','filter','aa','both')}
}
if(($Modes|Sort-Object -Unique).Count -ne $Modes.Count){throw 'Duplicate sequence mode'}
if($Original){
    if($Sequence){throw 'Original runs the unmodified renderer without sequence hooks'}
    $ControlOnly=$true
}
if($VerifyOriginal){
    if($Original -or $Sequence){throw 'VerifyOriginal requires an instrumented build without effects'}
    $VerifyOriginal=(Resolve-Path -LiteralPath $VerifyOriginal).Path
    if(!(Test-Path "$VerifyOriginal/original.txt")){throw 'Missing original renderer reference'}
    $ControlOnly=$true
}
Push-Location "$PSScriptRoot/../../.."
try{
    . ./env.ps1
    $id=[guid]::NewGuid().ToString('N')
    $d=(New-Item -ItemType Directory -Path "out/quality-runtime-$id").FullName
    Write-Output $d
    $lab='out/rd-preview'
    $lib='out/dynarmic-arm64/libretro_cpu.so'
    $game='out/rd-lab/game.so'
    if((Get-FileHash $game).Hash -ne 'A3A29A431EDCB77400CB97C5024F2CC4773714279C47351C299E0A4249AB920C'){throw 'Unexpected game input'}
    Get-FileHash $game,"$lab/sample.bin","$lab/arm-lab.a",$lib,'native/preview/renderer.cpp','tests/native/frame.cpp' |
        Select-Object Path,Hash | ConvertTo-Json | Set-Content "$d/inputs.json"
    if($VerifyOriginal -and (Get-FileHash "$VerifyOriginal/inputs.json").Hash -ne (Get-FileHash "$d/inputs.json").Hash){
        throw 'Original inputs changed'
    }
    function Set-RuntimeHook([string]$key,[string]$replacement){
        if($script:source.Split($key,[StringSplitOptions]::None).Length -ne 2){throw "Source changed $key"}
        $script:source=$script:source.Replace($key,$replacement)
    }
    $source=Get-Content tests/native/frame.cpp -Raw
    Set-RuntimeHook '#include <windows.h>' '#include <cstring>'
    Set-RuntimeHook 'HWND window=nullptr;' 'void* window=nullptr;'
    Set-RuntimeHook 'window=CreateWindowExW(0,L"STATIC",L"",WS_POPUP,0,0,width,height,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);' 'return 4;'
    Set-RuntimeHook 'if(window)DestroyWindow(window);' ''
    if($Original){
        # Put scripted-time selection in the harness. Compile the actual
        # renderer source below, without substitutions or quality defines.
        Set-RuntimeHook 'Live live{window,&replay,next};' @'
    Live live{window,&replay,[](void* data,uint32_t frame,uint32_t* clock,uint64_t* event,uint32_t guard){
        int result=next(data,frame,clock,event,guard);
        return result==1?4:result;
    }};
'@
    }
    if($Sequence){
        if($ControlOnly){throw 'Use -Sequence -Modes base for a continuous control'}
        Set-RuntimeHook '#if defined(RD_FIXED_DRAW) || defined(RD_LIVE_DRAW) || defined(RD_DIRECT_TEST)' '#if 1'
        Set-RuntimeHook '#ifdef RD_DIRECT_TEST
                    // On 20:9' '#if 1
                    // On 20:9'
    }
    $source|Set-Content "$d/frame.cpp" -Encoding utf8
    # Use the existing silent mixer in the generated test copy.
    (Get-Content native/preview/audio.cpp -Raw).Replace('#ifdef __ANDROID__','#if 0')|Set-Content "$d/audio.cpp" -Encoding utf8
    if(!$Original){
    $source=Get-Content native/preview/renderer.cpp -Raw
    # Rust reads RD_RATE_TEST only on Windows. Callback 4 selects the same
    # bounded poll clock on Android without changing the frame or touch data.
    Set-RuntimeHook 'int result=live?live->next(live->user,frame,clock,event,guard):-1;' 'int result=live?live->next(live->user,frame,clock,event,guard):-1;if(result==1)result=4;'
    Set-RuntimeHook 'struct GL {' @'
#include "probe.h"
struct GL {
    PostStudy post;
    void qualityTarget(){
        if(!std::getenv("RD_OWN_TARGET"))return;
        post.w=width;post.h=height;
        GLint previous=0;glGetIntegerv(GL_TEXTURE_BINDING_2D,&previous);
        glGenFramebuffers(1,&post.screen);glBindFramebuffer(GL_FRAMEBUFFER,post.screen);
        GLuint col=post.tex(false),dep=post.tex(true);
        glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,col,0);
        glFramebufferTexture2D(GL_FRAMEBUFFER,0x821A,GL_TEXTURE_2D,dep,0);
        glBindTexture(GL_TEXTURE_2D,previous);
        ensure(glCheckFramebufferStatus(GL_FRAMEBUFFER)==GL_FRAMEBUFFER_COMPLETE&&!glGetError(),"own target");
        std::fprintf(stderr,"TARGET %s %s %dx%d\n",glGetString(GL_RENDERER),glGetString(GL_VERSION),width,height);
    }
'@
    Set-RuntimeHook 'glClearColor(0,0,0,1);glClear(GL_COLOR_BUFFER_BIT);' 'qualityTarget();glClearColor(0,0,0,1);glClear(GL_COLOR_BUFFER_BIT);'
    Set-RuntimeHook 'glBindFramebuffer(a[0],a[1]);target(a[1]);' 'glBindFramebuffer(a[0],a[1]?a[1]:post.screen);target(a[1]);'
    Set-RuntimeHook 'glBindFramebuffer(GL_FRAMEBUFFER,0);glPixelStorei' 'glBindFramebuffer(GL_FRAMEBUFFER,gl.post.screen);glPixelStorei'
    Set-RuntimeHook 'glGetIntegerv(a[0],tmp);' 'glGetIntegerv(a[0],tmp);if(a[0]==GL_FRAMEBUFFER_BINDING&&!framebuffer)tmp[0]=0;'
    Set-RuntimeHook '!=ids+a[0])target(0);' '!=ids+a[0]){glBindFramebuffer(GL_FRAMEBUFFER,post.screen);target(0);}'
    Set-RuntimeHook 'glDeleteTextures(a[0],ids);' 'post.sampler.erase(ids,a[0]);glDeleteTextures(a[0],ids);'
    Set-RuntimeHook 'const auto r=gl.call(fn,args);' 'if(gl.post.pick){gl.post.sampler.upload(fn,args);gl.post.before(fn,args,gl.framebuffer,gl.width,gl.height);}const auto r=gl.call(fn,args);gl.post.sampler.end();'
    Set-RuntimeHook 'ensure(!glGetError(),"readback");' 'ensure(!glGetError(),"readback");if(gl.post.pick){gl.post.sampler.report();gl.post.render();}'
    Set-RuntimeHook 'extern "C" int preview_finish(void* ctx,uint32_t frame){' 'extern "C" int preview_finish(void* ctx,uint32_t frame){static_cast<GL*>(ctx)->post.finish(frame+1);'
    if($Sequence){
        Set-RuntimeHook '#include "probe.h"' ('#include "probe.h"'+[Environment]::NewLine+'#include "quality/sequence.h"')
        if($Effects){Set-RuntimeHook '#include "texture_pack.h"' ('#include "texture_pack.h"'+[Environment]::NewLine+'#define RD_EFFECTS'+[Environment]::NewLine+'#include "color_lut.h"')}
        Set-RuntimeHook 'PostStudy post;' 'PostStudy post;QualitySequence sequence;'
        Set-RuntimeHook 'if(window)ensure(eglSwapInterval(display,1),"swap interval");' 'if(window)ensure(eglSwapInterval(display,1),"swap interval");sequence.aa.open(display,surface,context,cfg);'
        Set-RuntimeHook 'textures.release();' 'sequence.aa.release();textures.release();'
        Set-RuntimeHook 'glBindTexture(GL_TEXTURE_2D,previous);' 'glBindTexture(GL_TEXTURE_2D,previous);sequence.setup(post,col);'
        Set-RuntimeHook 'if(gl.post.pick){gl.post.sampler.upload(fn,args);gl.post.before(fn,args,gl.framebuffer,gl.width,gl.height);}' 'gl.sequence.before(gl.post,fn,args,gl.framebuffer);'
        Set-RuntimeHook 'static_cast<GL*>(ctx)->post.finish(frame+1);' @'
        auto& owner=*static_cast<GL*>(ctx);
        try{owner.sequence.finish(owner.post,frame,owner.framebuffer);}
        catch(const std::exception& e){owner.error=e.what();return 1;}
'@
    }
    if($TextureCache){
        Set-RuntimeHook '#include "texture_pack.h"' "#include `"texture_pack.h`"`n#include `"texture_worker.h`""
        Set-RuntimeHook '#include "probe.h"' "#include `"probe.h`"`n#include `"quality/auto-texture.h`""
        Set-RuntimeHook 'PostStudy post;' 'PostStudy post; AutoTexture autoTex;'
        Set-RuntimeHook 'textures.release();' 'autoTex.release();textures.release();'
        Set-RuntimeHook 'post.sampler.erase(ids,a[0]);' 'for(unsigned j=0;j<a[0];++j)autoTex.erase(ids[j]);post.sampler.erase(ids,a[0]);'
        Set-RuntimeHook 'textures.observe(a,data,row,sub);' 'textures.observe(a,data,row,sub);autoTex.observe(post.sampler,a,data,row,sub);'
        Set-RuntimeHook 'static_cast<GL*>(ctx)->post.finish(frame+1);' 'static_cast<GL*>(ctx)->autoTex.finish();static_cast<GL*>(ctx)->post.finish(frame+1);'
        Set-RuntimeHook 'const auto r=gl.call(fn,args);' 'gl.autoTex.before(gl.post,fn,args,gl.framebuffer);const auto r=gl.call(fn,args);gl.autoTex.end();'
    }
    $source|Set-Content "$d/renderer.cpp" -Encoding utf8
    $source=Get-Content tests/native/postfx/probe.h -Raw
    Set-RuntimeHook 'struct PostStudy : PostCapture {' 'struct PostStudy : PostCapture { GLuint screen=0;'
    $source.Replace('snapshot();','snapshot(screen);')|Set-Content "$d/probe.h" -Encoding utf8
    $source=Get-Content tests/native/postfx/capture.h -Raw
    Set-RuntimeHook '{"pass","aa","mask"}' '{"pass","aa","mask","depth"}'
    $source|Set-Content "$d/capture.h" -Encoding utf8
    $source=& "$PSScriptRoot/assemble-shader.ps1" -Effects:$Effects
    $source|Set-Content "$d/edge.frag" -Encoding utf8
    }
    $opts=@('--target=aarch64-linux-android29','-std=c++20','-O3','-DRD_QUALITY','-static-libstdc++','-Wl,-z,max-page-size=16384','-Wl,--no-undefined',
       '-Inative/rd','-Inative/preview','-Itests/native','-Itests/native/postfx','-I.tools/reference/dynarmic/src','-I.tools/reference/dynarmic/externals/mcl/include')
    $rendererPath="$d/renderer.cpp"
    if($Original){
        $rendererPath='native/preview/renderer.cpp'
        $opts=$opts | Where-Object {$_ -ne '-DRD_QUALITY'}
        'Original renderer, pbuffer, harness clock' | Set-Content "$d/original.txt"
    }
    & "$llvm/clang++.exe" @opts "$d/frame.cpp" $rendererPath "$d/audio.cpp" "$lab/arm-lab.a" $lib -llog -ldl -lm -lEGL -lGLESv2 -landroid -o "$d/run"
    if($BuildOnly){Write-Output 'PASS compiled ARM64 replay';return}
    function Invoke-RuntimeAdb { & "$env:ANDROID_HOME/platform-tools/adb.exe" -s $Serial @args; if($LASTEXITCODE){throw "adb failed ($LASTEXITCODE)"} }
    $p="/data/local/tmp/rd-quality-runtime-$id"
    function Confirm-IdleDevice {
        if((Invoke-RuntimeAdb shell getprop ro.product.model).Trim() -ne 'M610BB'){throw 'Wrong device'}
        if(Invoke-RuntimeAdb shell "dumpsys activity activities | grep -E 'topResumedActivity|mResumedActivity' | grep 'local.mc2.runner' || true"){throw 'Runner is foreground'}
        $others=Invoke-RuntimeAdb shell "ls -d /data/local/tmp/rd-* 2>/dev/null | grep -v -x '$p' || true"
        if($others){throw 'Another RetroDroid device workspace is present. Defer this test.'}
    }
    Confirm-IdleDevice
    Invoke-RuntimeAdb shell mkdir -m 700 $p
    try{
        Invoke-RuntimeAdb shell "cd $p && mkdir -p tests/native/quality seed profile"
        foreach($file in @("$d/run",$lib,$game,"$lab/sample.bin")){Invoke-RuntimeAdb push $file "$p/" | Out-Null}
        if(!$Original){Invoke-RuntimeAdb push "$d/edge.frag" "$p/tests/native/quality/" | Out-Null}
        foreach($slot in 0..3){Invoke-RuntimeAdb push "out/rd-060/rvanilla60-profile/slot$slot" "$p/seed/" | Out-Null}
        Invoke-RuntimeAdb shell chmod 700 "$p/run"
        if($TextureCache){
            . "$PSScriptRoot/cache-replay.ps1"
            return
        }
        if($Sequence){
            [ordered]@{IsolateAA=[bool]$IsolateAA;Temporal=[bool]$Temporal;Modes=$Modes;Width=1280;Height=720;ClockHz=60;Sync='glFinish';GpuWait=[bool]$GpuWait} |
                ConvertTo-Json | Set-Content "$d/sequence-config.json"
            foreach($variant in $Modes){
                Confirm-IdleDevice
                $mode=@{base=0;af2=1;af4=1;filter=1;aa=2;both=3;copy=2;draw=2;lite=2;fx=2}[$variant]
                $diag=@{copy='RD_COPY_ONLY=1';draw='RD_DRAW_ONLY=1'}[$variant]
                if($variant -eq 'fx'){$diag='RD_EFFECT_MASK=28'}
                if($variant -eq 'lite'){$diag='RD_EFFECT_MASK=32'}
                if($variant -in 'af2','af4'){$diag="RD_AF_LIMIT=$($variant.Substring(2))"}
                if($Temporal){$diag="$diag RD_STRIPS=1"}
                if($IsolateAA){$diag="$diag RD_AA_ISOLATE=1"}
                if($GpuWait){$diag="$diag RD_POST_GPU_WAIT=1"}
                $cmd="cd $p && rm -f profile/slot? profile/pending check-*.rgba output.bin && cp seed/slot? profile/ && LD_LIBRARY_PATH=$p RD_TEST_SIZE=1280x720 RD_OWN_TARGET=1 RD_POST_DIR=check RD_SEQUENCE=$mode $diag RD_LAB_SWEEP=1 RD_RATE_TEST=60 RD_TEST_PROFILE=$p/profile ./run game.so sample.bin 4400 output.bin 155 4 2>&1"
                Write-Output "RUN sequence $variant"
                $log="$d/$variant.log"
                try{Invoke-RuntimeAdb shell $cmd | Set-Content $log}
                catch{Get-Content $log -Tail 10;throw}
                if(!(Select-String -Path $log -Pattern '^PASS GLES2 frames=4400 ' -Quiet) -or
                    !(Select-String -Path $log -Pattern "^SUMMARY mode=$mode samples=650 " -Quiet)){
                    Get-Content $log -Tail 8;throw "Incomplete sequence $variant"
                }
                if($GpuWait -and $mode -eq 2 -and !(Select-String -Path $log -Pattern '^GPU_WAIT transfers=[1-9]\d*$' -Quiet)){
                    throw "Missing GPU waits $variant"
                }
                foreach($shot in 3900,4020,4210,4260,4309,4359,4400){
                    Invoke-RuntimeAdb pull "$p/check-$shot.rgba" "$d/$variant-$shot.rgba" | Out-Null
                    if(Select-String -Path $log -Pattern "^SEQ $shot \d+ 1 1 " -Quiet){
                        Invoke-RuntimeAdb pull "$p/check-$shot-source.rgba" "$d/$variant-$shot-source.rgba" | Out-Null
                        Invoke-RuntimeAdb pull "$p/check-$shot-mask.rgba" "$d/$variant-$shot-mask.rgba" | Out-Null
                        if($variant -eq 'fx'){
                            foreach($flag in 4,8,16,64){
                                Invoke-RuntimeAdb pull "$p/check-$shot-$flag.rgba" "$d/$variant-$shot-$flag.rgba" | Out-Null
                            }
                        }
                    }
                }
                Get-Content $log | Where-Object {$_ -match '^SUMMARY |^QUALITY considered|^PASS GLES2'}
                if($Temporal){
                    Invoke-RuntimeAdb pull "$p/check-strip.gray" "$d/$variant.gray" | Out-Null
                    if((Get-Item "$d/$variant.gray").Length -ne 40550400){throw "Bad temporal sample $variant"}
                }
                Confirm-IdleDevice
            }
            $Scenes=@()
        }
        foreach($scene in $Scenes){
            $frame=@{menu=330;prison=2375;oil=3900;burst=4020}[$scene]
            $scenario=if($scene -in 'oil','burst'){4}else{2}
            $seed=if($scenario -eq 4){'cp seed/slot? profile/ &&'}else{''}
            $variants=if($ControlOnly){'control'}else{'control','capture','filter'}
            foreach($variant in $variants){
                Confirm-IdleDevice
                if($variant -eq 'filter' -and !(Test-Path "$d/$scene-aa.rgba")){continue}
                $suffix=@{control='-control';capture='';filter='-filter'}[$variant]
                $stem="$d/$scene$suffix"
                $pick=if($variant -eq 'control'){0}else{$frame}
                $af=if($variant -eq 'filter'){'RD_QUALITY_AF=1'}else{''}
                $own=if($VerifyOriginal -or $Original){''}else{'RD_OWN_TARGET=1'}
                $cmd="cd $p && rm -f profile/slot? profile/pending check-*.rgba output.bin && $seed LD_LIBRARY_PATH=$p RD_TEST_SIZE=1280x720 $own RD_POST_DIR=check RD_POST_FRAME=$pick $af RD_RATE_TEST=60 RD_TEST_PROFILE=$p/profile ./run game.so sample.bin $frame output.bin 155 $scenario 2>&1"
                Write-Output "RUN $scene $variant"
                try{Invoke-RuntimeAdb shell $cmd | Set-Content "$stem.log"}
                catch{Get-Content "$stem.log" -Tail 12;throw}
                if(!(Select-String -Path "$stem.log" -Pattern "^PASS GLES2 frames=$frame " -Quiet)){Get-Content "$stem.log" -Tail 10;throw "bad frame $scene"}
                Invoke-RuntimeAdb pull "$p/output.bin" "$stem.bin" | Out-Null
                if((Get-Item "$stem.bin").Length -ne 3686400){throw 'image size'}
                if($VerifyOriginal){
                    $expected="$VerifyOriginal/$scene-control"
                    foreach($ext in 'bin','log'){
                        if((Get-FileHash "$expected.$ext").Hash -ne (Get-FileHash "$stem.$ext").Hash){throw "Original mismatch $scene.$ext"}
                    }
                    "PASS original $scene image and runtime counters identical" | Tee-Object -Append -FilePath "$d/verified.txt"
                }
                if($variant -eq 'capture' -and (Get-FileHash "$stem.bin").Hash -ne (Get-FileHash "$d/$scene-control.bin").Hash){throw "capture changed $scene"}
                if(Select-String -Path "$stem.log" -Pattern '^POST captured' -Quiet){
                    foreach($tag in 'pass','scene','mask','aa','depth'){Invoke-RuntimeAdb pull "$p/check-$tag.rgba" "$stem-$tag.rgba" | Out-Null}
                }
                Get-Content "$stem.log" | Where-Object {$_ -match '^PASS GLES2|^POST captured|^POST bypass|^QUALITY considered'}
            }
        }
    }finally{
        if($p -cnotmatch '^/data/local/tmp/rd-quality-runtime-[a-f0-9]{32}$'){throw 'unsafe test path'}
        Invoke-RuntimeAdb shell "cd $p && rm -f run game.so sample.bin libretro_cpu.so output.bin check-*.rgba check-strip.gray tests/native/quality/edge.frag seed/slot? profile/slot? profile/pending && rmdir tests/native/quality tests/native tests seed profile && cd .. && rmdir $p && test ! -e $p"
        Write-Output 'PASS device directory removed'
    }
    if($Sequence){
        if($Effects){
            if(!(@('base','aa','lite','fx')|Where-Object {$_ -notin $Modes})){
                & "$PSScriptRoot/effects-report.ps1" -Folder $d
            }
            return
        }
        if(!(@('base','filter','aa','both')|Where-Object {$_ -notin $Modes})){
            $allStrips=$Temporal -and ('af2' -in $Modes) -and ('af4' -in $Modes)
            & "$PSScriptRoot/sequence-report.ps1" -Folder $d -Temporal:$allStrips
        }
    }elseif(!$ControlOnly){
        & "$PSScriptRoot/runtime-report.ps1" -Folder $d -Scenes $Scenes
    }
}finally{Pop-Location}
