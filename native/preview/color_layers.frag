#version 300 es
// Append enhance.glsl. Inputs are matching RGBA8 surfaces, with the same
// origin and sampling grid as the output. No depth or engine profile.
precision highp float;
precision highp int;
uniform highp sampler2D scene,finalColor;
uniform int flags;
uniform bool layersReady;
out vec4 result;

ivec2 bound(ivec2 p){return clamp(p,ivec2(0),textureSize(scene,0)-1);}
vec3 color(ivec2 p){return texelFetch(scene,bound(p),0).rgb;}
// All neighbor samples come exclusively from the clean pre-overlay image.
bool skip(ivec2 p){return false;}
vec3 enhanced(ivec2 p,vec3 c,int flags);

void main(){
    ivec2 p=ivec2(gl_FragCoord.xy);
    result=texelFetch(finalColor,p,0);
    // The host asserts same-frame provenance, never inferred from dimensions.
    if(!layersReady || flags==0 || textureSize(scene,0)!=textureSize(finalColor,0))return;
    if(any(notEqual(texelFetch(scene,p,0),result)))return;
    result.rgb=enhanced(p,result.rgb,flags);
}
