# Same shader assembly for the desktop replay and the standalone ARM64 test.
param([switch]$Effects)
$ErrorActionPreference='Stop'
function Set-ShaderHook([string]$key,[string]$replacement){
    if($script:source.Split($key,[StringSplitOptions]::None).Length -ne 2){throw "Shader changed $key"}
    $script:source=$script:source.Replace($key,$replacement)
}
$script:source=Get-Content "$PSScriptRoot/edge.frag" -Raw
Set-ShaderHook 'if(mode==0)return;' @'
    if(mode==0)return;
    if(mode==3){
        uint v=uint(round(texelFetch(zbuf,p,0).r*16777215.));
        outputColor=vec4(uvec3(v>>16,(v>>8)&255u,v&255u),255)/255.;
        return;
    }
'@
if($Effects){
    Set-ShaderHook 'void main(){' ((Get-Content "$PSScriptRoot/../../../native/preview/enhance.glsl" -Raw)+[Environment]::NewLine+'void main(){')
    Set-ShaderHook 'if(overlay||blocked)return;' 'if(overlay||blocked)return; if(mode>=4){outputColor.rgb=enhanced(p,src.rgb,mode);return;}'
}
$script:source
