#requires -Version 7.0
param([string]$ProfileDir='out/rd-060/rvanilla60-profile',[int]$Width=1280,[int]$Height=720,[string[]]$Scenes=@('oil','prison','burst','menu'),[switch]$Quality)
$ErrorActionPreference='Stop'
$PSNativeCommandUseErrorActionPreference=$true
Push-Location "$PSScriptRoot/../../.."
try{
    $qa=(New-Item -ItemType Directory -Path ('out/postfx-'+[guid]::NewGuid().ToString('N'))).FullName
    Write-Output $qa
    $env:TEMP=$env:TMP=$qa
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

    $renderer=Get-Content native/preview/renderer.cpp -Raw
    function Set-PostHook([string]$key,[string]$value){
        if($script:renderer.Split($key,[StringSplitOptions]::None).Length -ne 2){throw "Hook changed $key"}
        $script:renderer=$script:renderer.Replace($key,$value)
    }
    Set-PostHook 'struct GL {' "#include `"postfx/probe.h`"`nstruct GL { PostStudy post;"
    if($Quality){
        $opts+='-DRD_QUALITY'
        Set-PostHook 'glDeleteTextures(a[0],ids);' 'post.sampler.erase(ids,a[0]);glDeleteTextures(a[0],ids);'
        Set-PostHook 'const auto r=gl.call(fn,args);' 'gl.post.sampler.upload(fn,args);gl.post.before(fn,args,gl.framebuffer,gl.width,gl.height);const auto r=gl.call(fn,args);gl.post.sampler.end();'
    }else{
        Set-PostHook 'const auto r=gl.call(fn,args);' 'gl.post.before(fn,args,gl.framebuffer,gl.width,gl.height);const auto r=gl.call(fn,args);'
    }
    Set-PostHook 'ensure(!glGetError(),"readback");' 'ensure(!glGetError(),"readback");gl.post.render();'
    if($Quality){Set-PostHook 'gl.post.render();' 'gl.post.sampler.report();gl.post.render();'}
    Set-PostHook 'extern "C" int preview_finish(void* ctx,uint32_t frame){' 'extern "C" int preview_finish(void* ctx,uint32_t frame){static_cast<GL*>(ctx)->post.finish(frame+1);'
    $renderer|Set-Content "$qa/renderer.cpp" -Encoding utf8
    & "$bin/clang++.exe" @opts tests/native/frame.cpp "$qa/renderer.cpp" native/preview/audio.cpp "$lab/libpreview.a" out/dyn-host/rd.o @hostLibs "$lab/libEGL.a" "$lab/libGLESv2.a" -luser32 -lws2_32 -luserenv -lbcrypt -lntdll -ldbghelp -lsynchronization -o "$qa/study.exe"
    $env:RD_TEST_SCALE='1'
    $env:RD_TRACE_AUDIO='1'
    $env:RD_RATE_TEST='60'
    $env:RD_TEST_SIZE="${Width}x${Height}"
    $env:RD_TEXTURE_PACK=$null
    foreach($scene in $Scenes){
        $frame=@{oil=3900;prison=2375;burst=4020;menu=330}[$scene]
        if(!$frame){throw "Unknown scene $scene"}
        $scenario=if($scene -in 'oil','burst'){4}else{2}
        $variants=if($Quality){'','-control','-filter'}else{'','-control'}
        foreach($variant in $variants){
            $env:RD_POST_FRAME=if($variant -eq '-control'){'0'}else{"$frame"}
            $env:RD_QUALITY_AF=$null
            if($variant -eq '-filter'){
                # Offline preflight. Only replay a filter candidate if the original
                # frame had a usable world pass. No per-game name allowlist.
                if(!(Test-Path "$qa/$scene-aa.rgba")){continue}
                $env:RD_QUALITY_AF='1'
            }
            $stem="$qa/$scene$variant"
            $env:RD_TEST_PROFILE=(New-Item -ItemType Directory -Path "$stem-profile").FullName
            if($scenario -eq 4){Copy-Item "$ProfileDir/slot[0-3]" $env:RD_TEST_PROFILE}
            $env:RD_POST_DIR=$stem
            & "$qa/study.exe" out/rd-lab/game.so "$lab/sample.bin" $frame "$stem.bin" 155 $scenario *> "$stem.log"
            if(!(Select-String -Path "$stem.log" -Pattern "^PASS GLES2 frames=$frame " -Quiet)){throw "failed $stem"}
        }
        if((Get-FileHash "$qa/$scene.bin").Hash -ne (Get-FileHash "$qa/$scene-control.bin").Hash){throw "capture altered $scene"}
        Write-Output "PASS $scene identical original frame"
    }
    $folder=if($Quality){'tests/native/quality'}else{'tests/native/postfx'}
    java '-Djava.awt.headless=true' "$folder/Report.java" $qa $Width $Height @Scenes
    if($Scenes.Count -eq 4){Copy-Item "$folder/index.html" "$qa/index.html"}
}finally{Pop-Location}
