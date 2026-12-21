#requires -Version 7.0
# Write a NEW translation unit in a private build folder, never the live source.
param([Parameter(Mandatory)][string]$OutputFile)
$ErrorActionPreference='Stop'
$source=Get-Content -LiteralPath "$PSScriptRoot/renderer.cpp" -Raw
function Add-EconomyHook([string]$Key,[string]$Body){
    if($script:source.Split($Key,[StringSplitOptions]::None).Length -ne 2){throw "Renderer changed at $Key"}
    $script:source=$script:source.Replace($Key,$Body)
}
Add-EconomyHook '#include "texture_pack.h"' @'
#include "texture_pack.h"
#include "economy.h"
#if defined(RD_FIXED_DRAW) || defined(RD_LIVE_DRAW)
#error Economy requires direct rendering
#endif
'@
Add-EconomyHook 'TexturePack textures;' 'TexturePack textures; Economy economy;'
Add-EconomyHook 'report+=owner->textures.report();' @'
report+=owner->textures.report();
        // Read render-thread counters only. Worker cache statistics require shutdown.
        const auto& quality=owner->economy;
        if(quality.active && quality.proxy){
            const auto& p=*quality.proxy;
            report+="\neconomy active=1 af="+std::to_string(int(p.af))+
                " uploads="+std::to_string(p.uploads)+" draws="+std::to_string(p.draws)+
                " restored="+std::to_string(p.restored)+" errors="+std::to_string(p.errors)+
                " residentKiB="+std::to_string(p.resident/1024)+" maxUploadUs="+std::to_string(p.maxUploadUs);
        }else{
            report+=live->textures && *live->textures?"\neconomy active=0 manualPack":"\neconomy active=0 fallback";
        }
'@
Add-EconomyHook 'if(live)gl.textures.open(live->textures);' @'
if(live)gl.textures.open(live->textures);
#ifdef __ANDROID__
            // Host layout: <private files>/profiles/<slot>. Keep cache out of saves.
            if(live && live->window && live->profile){
                try{
                    std::filesystem::path profiles=std::filesystem::path(live->profile).parent_path();
                    if(profiles.is_absolute() && profiles.filename()=="profiles"){
                        auto root=profiles.parent_path()/"rd-economy-v1";
                        gl.economy.open(root.c_str(),live->textures);
                    }
                }catch(const std::exception&){ /* keep the original renderer */ }
            }
#elif defined(_WIN32)
            if(live)gl.economy.open(std::getenv("RD_ECONOMY_DIR"),live->textures);
#endif
'@
Add-EconomyHook 'textures.release();' @'
#ifdef _WIN32
            economy.release(true);
#else
            economy.release();
#endif
            textures.release();
'@
Add-EconomyHook 'textures.observe(a,data,row,sub);' 'textures.observe(a,data,row,sub);economy.observe(a,data,row,sub);'
Add-EconomyHook 'glDeleteTextures(a[0],ids);' 'economy.erase(ids,a[0]);glDeleteTextures(a[0],ids);'
Add-EconomyHook 'const auto r=gl.call(fn,args);' @'
gl.economy.before(fn,args,gl.framebuffer);
        const auto r=gl.call(fn,args);
        gl.economy.end();
'@
Add-EconomyHook 'extern "C" int preview_finish(void* ctx,uint32_t frame){' @'
extern "C" int preview_finish(void* ctx,uint32_t frame){
    static_cast<GL*>(ctx)->economy.finish();
'@
$stream=[IO.File]::Open($ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($OutputFile),[IO.FileMode]::CreateNew)
try{$stream.Write([Text.Encoding]::UTF8.GetBytes($source))}finally{$stream.Dispose()}
