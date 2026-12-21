# Run a wall-clock pair on an offscreen target, using only a disposable test
# checkpoint. No installation, interaction with the lock screen or audible output.
param([Parameter(Mandatory)][string]$Device,[Parameter(Mandatory)][string]$Work,
      [Parameter(Mandatory)][string]$ProfileDir)
$ErrorActionPreference='Stop'
$PSNativeCommandUseErrorActionPreference=$true
Push-Location "$PSScriptRoot/../.."
try{
    . ./env.ps1
    $work=(Resolve-Path $Work).Path
    $id=[guid]::NewGuid().ToString('N')
    $out=(New-Item -ItemType Directory "out/compare-live-$id").FullName
    Write-Host "Output $out"
    $cpu="$work/lib/arm64-v8a/libretro_cpu.so"
    $screen=Get-Content "$work/src/screen.rs" -Raw
    if(!$screen.Contains('if frame==2375') -or $screen.Contains('clock=frame*1000/60;') -or
       !$screen.Contains('state.start.set(Some(Instant::now()))') -or
       !(Select-String -Path "$work/src/profile.rs" -SimpleMatch 'assert!(self.root.is_none())' -Quiet)){
        throw 'Requires isolated live build with detached profile'
    }
    $audio=Get-Content "$work/live-audio.cpp" -Raw
    $marker='return AAUDIO_CALLBACK_RESULT_CONTINUE;'
    if(!$audio.Contains('sinkFrames.fetch_add') -or $audio.Split($marker).Length -ne 2){throw 'Check callback layout'}
    # The mixer and counters run normally. Silence only the final device buffer.
    [IO.File]::WriteAllText("$out/audio.cpp",$audio.Replace($marker,'std::fill_n(out,frames*2,0.f);'+$marker))
    # Some Adreno drivers return a blank pbuffer. Redirect only the private
    # harness default framebuffer, preserving the guest's zero binding.
    $renderer=Get-Content native/preview/renderer.cpp -Raw
    function Set-CompareRendererHook([string]$anchor,[string]$replacement){
        if([regex]::Matches($script:renderer,[regex]::Escape($anchor)).Count -ne 1){throw "Check renderer: $anchor"}
        $script:renderer=$script:renderer.Replace($anchor,$replacement)
    }
    Set-CompareRendererHook 'struct GL {' @'
struct GL {
    GLuint testTarget=0;
    void setupTarget(){
        GLint prior=0;
        glGetIntegerv(GL_RENDERBUFFER_BINDING,&prior);
        glGenFramebuffers(1,&testTarget);
        glBindFramebuffer(GL_FRAMEBUFFER,testTarget);
        GLuint rb[2]{};
        glGenRenderbuffers(2,rb);
        glBindRenderbuffer(GL_RENDERBUFFER,rb[0]);
        glRenderbufferStorage(GL_RENDERBUFFER,0x8058,width,height); // RGBA8
        glFramebufferRenderbuffer(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_RENDERBUFFER,rb[0]);
        glBindRenderbuffer(GL_RENDERBUFFER,rb[1]);
        glRenderbufferStorage(GL_RENDERBUFFER,0x88f0,width,height); // D24S8
        glFramebufferRenderbuffer(GL_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_RENDERBUFFER,rb[1]);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER,GL_STENCIL_ATTACHMENT,GL_RENDERBUFFER,rb[1]);
        glBindRenderbuffer(GL_RENDERBUFFER,prior);
        ensure(!glGetError() && glCheckFramebufferStatus(GL_FRAMEBUFFER)==GL_FRAMEBUFFER_COMPLETE,"offscreen target");
    }
'@
    Set-CompareRendererHook 'glClearColor(0,0,0,1);glClear(GL_COLOR_BUFFER_BIT);' 'setupTarget();glClearColor(0,0,0,1);glClear(GL_COLOR_BUFFER_BIT);'
    Set-CompareRendererHook 'glBindFramebuffer(a[0],a[1]);target(a[1]);' 'glBindFramebuffer(a[0],a[1]?a[1]:testTarget);target(a[1]);'
    Set-CompareRendererHook 'glBindFramebuffer(GL_FRAMEBUFFER,0);glPixelStorei' 'glBindFramebuffer(GL_FRAMEBUFFER,gl.testTarget);glPixelStorei'
    Set-CompareRendererHook 'glGetIntegerv(a[0],tmp);' 'glGetIntegerv(a[0],tmp);if(a[0]==GL_FRAMEBUFFER_BINDING&&!framebuffer)tmp[0]=0;'
    Set-CompareRendererHook '!=ids+a[0])target(0);' '!=ids+a[0]){glBindFramebuffer(GL_FRAMEBUFFER,testTarget);target(0);}'
    Set-CompareRendererHook 'const int colors=std::count_if(hist.begin(),hist.end(),[](unsigned n){return n>=8;});' 'const int colors=std::count_if(hist.begin(),hist.end(),[](unsigned n){return n>=8;});std::fprintf(stderr,"RD_TARGET bins=%d dominant=%u\n",colors,*std::max_element(hist.begin(),hist.end()));'
    Set-CompareRendererHook 'extern "C" int preview_finish(void* ctx,uint32_t frame){' @'
extern "C" int preview_finish(void* ctx,uint32_t frame){
    if(frame==300 || frame==1300 || frame==1650 || frame==1800 || frame==2000 || frame==2200){
        auto& scene=*static_cast<GL*>(ctx);
        GLint prior=0;glGetIntegerv(GL_FRAMEBUFFER_BINDING,&prior);
        glBindFramebuffer(GL_FRAMEBUFFER,scene.testTarget);
        std::array<uint8_t,96*96*4> probe{};
        glReadPixels(scene.width/2-48,scene.height/2-48,96,96,GL_RGBA,GL_UNSIGNED_BYTE,probe.data());
        glBindFramebuffer(GL_FRAMEBUFFER,prior);
        unsigned lo=255,hi=0;
        for(size_t i=0;i<probe.size();i+=4){
            lo=std::min(lo,unsigned(probe[i]));hi=std::max(hi,unsigned(probe[i]));
        }
        std::fprintf(stderr,"RD_CENTER f=%u target=%u before=%d red=%u..%u error=%u\n",frame,scene.testTarget,prior,lo,hi,glGetError());
    }
'@
    [IO.File]::WriteAllText("$out/renderer.cpp",$renderer)
    $opts=@('--target=aarch64-linux-android29','-std=c++20','-O3','-static-libstdc++','-Wl,-z,max-page-size=16384',
      '-Wl,--no-undefined','-Inative/rd','-Inative/preview','-Itests/native')
    & "$llvm/clang++.exe" @opts tests/native/live-compare.cpp "$out/renderer.cpp" "$out/audio.cpp" "$work/probe.a" $cpu -laaudio -llog -ldl -lm -lEGL -lGLESv2 -landroid -o "$out/run"
    Copy-Item $cpu "$out/libretro_cpu.so"
    & py -B tests/native/live-compare-device.py $Device $out $ProfileDir
    & py -B tests/native/live-compare-audit.py "$out/live.log"
}finally{Pop-Location}
