#requires -Version 7.0
# Direct desktop replay only. Always make private checkpoint copies.
param([string]$Root='out/rd-corridor-1797736740980',[string]$PrewarmFrom,[switch]$TouchEditor)
$ErrorActionPreference='Stop'
$PSNativeCommandUseErrorActionPreference=$true
Push-Location "$PSScriptRoot/../../.."
$prior=@{}
foreach($v in Get-ChildItem Env:RD_*){$prior[$v.Name]=$v.Value}
$old=@($env:TEMP,$env:TMP,$env:PATH)
try{
    foreach($key in $prior.Keys){[Environment]::SetEnvironmentVariable($key,$null)}
    . ./env.ps1
    $seed=(Resolve-Path "$Root/arcade-profile").Path
    $paths=0..3 | ForEach-Object {"$seed/slot$_"}
    $hashes=(Get-FileHash -LiteralPath $paths).Hash
    $d=(New-Item -ItemType Directory -Path ('out/quality-economy-'+[guid]::NewGuid().ToString('N'))).FullName
    Write-Output $d
    $env:TEMP=$env:TMP=$d
    $bin="$pwd/.tools/llvm-mingw-20261215-ucrt-x86_64/bin"
    $angle=Get-ChildItem "$env:LOCALAPPDATA/Programs/Microsoft VS Code/*/libEGL.dll" |
        Where-Object {Test-Path "$($_.DirectoryName)/libGLESv2.dll"} |
        Sort-Object LastWriteTime -Descending | Select-Object -First 1 -ExpandProperty DirectoryName
    if(!$angle){throw 'Missing ANGLE'}
    $env:PATH="$bin;$angle;$env:PATH"
    $base='out/rd-preview'
    $libs=@('src/dynarmic/libdynarmic.a','externals/mcl/src/libmcl.a','externals/fmt/libfmt.a','externals/zydis/libZydis.a','externals/zydis/zycore/libZycore.a') | ForEach-Object {"out/dyn-host/$_"}
    Get-FileHash -LiteralPath ($paths+@('out/rd-lab/game.so',"$base/sample.bin","$base/libpreview.a",'tests/native/frame.cpp','native/preview/renderer.cpp',"$Root/seal/step-2030.bin")) |
        Select-Object Path,Hash | ConvertTo-Json | Set-Content "$d/inputs.json"
    & ./native/preview/economy-renderer.ps1 -OutputFile "$d/release.cpp"
    $arm=@('--target=aarch64-linux-android29','-std=c++20','-O3','-DRD_HUD_CONTROLS','-static-libstdc++','-Wl,-z,max-page-size=16384','-Wl,--no-undefined','-Inative/rd','-Inative/preview','-fvisibility=hidden','-fPIC','-shared')
    & "$llvm/clang++.exe" @arm native/preview/jni.cpp "$d/release.cpp" native/preview/audio.cpp -laaudio "$base/arm-lab.a" out/dynarmic-arm64/libretro_cpu.so -llog -ldl -lm -lEGL -lGLESv2 -landroid -o "$d/check.so"
    & "$llvm/llvm-readelf.exe" -h -d "$d/check.so" | Set-Content "$d/arm64.txt"
    if(!(Select-String -Quiet -Pattern 'Machine:\s+AArch64' -Path "$d/arm64.txt")){throw 'ARM64 link'}
    'PASS ARM64 link'
    # Instrument the test copy only. Sample the full frame, then switch off
    # for ten frames to compare the restored rendering with the control.
    $hook='static_cast<GL*>(ctx)->economy.finish();'
    $audit=@'
    auto& owner=*static_cast<GL*>(ctx);
    auto& quality=owner.economy;
    quality.finish();
    owner.auditFrame=frame+1;
    using Clock=std::chrono::steady_clock;
    static Clock::time_point start;
    if(frame>=1950 && frame<=2030){
        glFinish();
        if(frame>=1970&&frame<2030)
            std::fprintf(stderr,"ECON_TIME %u %lld\n",frame,(long long)std::chrono::duration_cast<std::chrono::microseconds>(Clock::now()-start).count());
        if(frame==2030){
            if(owner.framebuffer)return 1;
            std::vector<uint8_t> bytes(size_t(owner.width)*owner.height*4);
            glReadPixels(0,0,owner.width,owner.height,GL_RGBA,GL_UNSIGNED_BYTE,bytes.data());
            FILE* f=std::fopen(std::getenv("RD_ECON_FRAME"),"wb");
            if(!f||std::fwrite(bytes.data(),1,bytes.size(),f)!=bytes.size()||std::fclose(f)||glGetError())return 1;
            quality.active=false;
        }
        start=Clock::now();
    }
'@
    $code=Get-Content -Raw "$d/release.cpp"
    if(!$code.Contains($hook)){throw 'Missing frame hook'}
    # Test only. On the next frame after the real capture, paint the scene
    # uniform gray at the archived probe boundary. This isolates subtitles
    # and translucent controls from changes to the underlying texture.
    $probe=@'
        if(gl.auditFrame==2031&&!gl.framebuffer&&!gl.gray){
            bool draw=fn=="glDrawArrays"||fn=="glDrawElements";
            GLfloat range[2]={};
            if(draw)glGetFloatv(GL_DEPTH_RANGE,range);
            if(gl.world&&((fn=="glClear"&&(args[0]&GL_DEPTH_BUFFER_BIT))||
                (draw&&!glIsEnabled(GL_DEPTH_TEST)&&glIsEnabled(GL_BLEND)&&range[0]>=.98f))){
                GLfloat old[4];glGetFloatv(GL_COLOR_CLEAR_VALUE,old);
                glClearColor(.5f,.5f,.5f,1);glClear(GL_COLOR_BUFFER_BIT);
                glClearColor(old[0],old[1],old[2],old[3]);gl.gray=true;
            }
            if(draw&&glIsEnabled(GL_DEPTH_TEST)&&range[0]<.98f)gl.world=true;
        }
        gl.economy.before(fn,args,gl.framebuffer);
        if(gl.gray&&gl.auditFrame==2031&&gl.economy.proxy&&gl.economy.proxy->previous)throw std::runtime_error("proxy on HUD");
'@
    $isolated=@'
    if(frame==2031){
        if(!owner.gray||owner.framebuffer)return 1;
        if(owner.study.layout.preset==5){
            const auto& layout=owner.study.layout;
            if(!layout.visible||layout.editor.editing||layout.editor.sizes!=HudEditor::defaults)return 1;
            std::fprintf(stderr,"ECON_HUD 2031 preset=5 defaultSizes=1\n");
        }
        std::vector<uint8_t> bytes(size_t(owner.width)*owner.height*4);
        glReadPixels(0,0,owner.width,owner.height,GL_RGBA,GL_UNSIGNED_BYTE,bytes.data());
        FILE* f=std::fopen(std::getenv("RD_ECON_HUD"),"wb");
        if(!f||std::fwrite(bytes.data(),1,bytes.size(),f)!=bytes.size()||std::fclose(f)||glGetError())return 1;
        quality.active=false;
    }
'@
    $audit=$audit.Replace('quality.active=false;','')+$isolated
    $code.Replace($hook,$audit).Replace('Economy economy;','Economy economy; unsigned auditFrame=0; bool world=false,gray=false;').Replace('gl.economy.before(fn,args,gl.framebuffer);',$probe)|Set-Content "$d/renderer.cpp"
    & "$bin/clang++.exe" -std=c++20 -O3 -static -DRD_HUD_CONTROLS -DRD_HUD_PROBE -Inative/rd -Inative/preview "-I$d" "-I$base/include" tests/native/frame.cpp "$d/renderer.cpp" native/preview/audio.cpp "$base/libpreview.a" out/dyn-host/rd.o @libs "$base/libEGL.a" "$base/libGLESv2.a" -luser32 -lws2_32 -luserenv -lbcrypt -lntdll -ldbghelp -lsynchronization -o "$d/run.exe"
    $env:RD_TEST_SIZE='1218x560'
    $env:RD_RATE_TEST='60'
    $env:RD_PAD_PRESET=if($TouchEditor){'5'}else{'3'}
    $env:RD_TRACE_AUDIO='1'
    $runs='base','cold','warm','hot'
    if($PrewarmFrom){
        $cache=New-Item -ItemType Directory "$d/cache"
        Copy-Item "$PrewarmFrom/cache/*.rdtc" -Destination $cache.FullName
        $runs='base','hot'
    }
    foreach($name in $runs){
        $env:RD_TEST_PROFILE=(New-Item -ItemType Directory "$d/$name-profile").FullName
        Copy-Item -LiteralPath $paths -Destination $env:RD_TEST_PROFILE
        $env:RD_ECONOMY_DIR=if($name -ne 'base'){"$d/cache"}else{$null}
        $env:RD_ECON_FRAME="$d/$name.rgba"
        $env:RD_ECON_HUD="$d/$name.hud"
        try{& "$d/run.exe" out/rd-lab/game.so "$base/sample.bin" 2040 "$d/$name.bin" 155 4 *> "$d/$name.log"}
        catch{Get-Content "$d/$name.log" -Tail 6;throw}
        $log=Get-Content "$d/$name.log"
        $log | Where-Object {$_ -match '^PASS GLES2|^SESSION |^AUTOTEX |^ECONOMY '}
        if(!($log -match '^PASS GLES2 frames=2040 ')){throw "Bad replay $name"}
        if($TouchEditor -and !($log -match '^ECON_HUD 2031 preset=5 defaultSizes=1$')){throw "Missing current HUD in $name"}
        $times=@($log | ForEach-Object {if($_ -match '^ECON_TIME \d+ (\d+)$'){[int]$Matches[1]}} | Sort-Object)
        if($times.Count -ne 60){throw 'Timing sample count'}
        "TIME $name median=$(($times[29]+$times[30])/2) p95=$($times[56]) us"
    }
    if(@((Get-FileHash "$d/*.bin").Hash | Sort-Object -Unique).Count -ne 1){throw 'Rollback mismatch'}
    if(@((Get-FileHash "$d/*.hud").Hash | Sort-Object -Unique).Count -ne 1){throw 'HUD mismatch'}
    if((Get-FileHash "$d/base.rgba").Hash -eq (Get-FileHash "$d/hot.rgba").Hash){throw 'No visible effect'}
    foreach($name in $runs){
        if($name -eq 'base'){continue}
        $line=(Select-String '^AUTOTEX ' "$d/$name.log").Line
        if(!$line -or $line -notmatch 'draws=([1-9]\d*) restored=\1 errors=0 '){throw "Texture restore $name"}
        if($name -eq 'hot' -and $line -notmatch 'hits=([1-9]\d*) built=0 .* submitted=\1 completed=\1 uploads=\1 '){throw 'Cache reuse'}
    }
    'PASS visible change, isolated HUD match, restored 2040 frame, cache reuse'
    if(($hashes -join ',') -ne ((Get-FileHash -LiteralPath $paths).Hash -join ',')){throw 'Seed changed'}
    'PASS seed hashes preserved'
}finally{
    foreach($v in Get-ChildItem Env:RD_*){[Environment]::SetEnvironmentVariable($v.Name,$null)}
    foreach($key in $prior.Keys){[Environment]::SetEnvironmentVariable($key,$prior[$key])}
    $env:TEMP,$env:TMP,$env:PATH=$old
    Pop-Location
}
