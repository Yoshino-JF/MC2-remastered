#version 300 es
precision highp float;
precision highp int;
uniform highp sampler2D scene, finalColor, zbuf, opaqueColor;
uniform vec3 bands;
uniform int mode;
out vec4 outputColor;
ivec2 pixel(ivec2 p){return clamp(p,ivec2(0),textureSize(scene,0)-1);}
float z(ivec2 p){return texelFetch(zbuf,pixel(p),0).r;}
vec3 rgb(ivec2 p){return texelFetch(scene,pixel(p),0).rgb;}
int layer(float d){return d<bands.x?0:d<bands.y?1:d<bands.z?2:3;}
// Local depth curvature only. Opposite samples cancel the slope of a plane.
// Reject different projections and large steps to avoid silhouette halos.
float valley(ivec2 p,ivec2 v,float center,int group){
    float a=z(p+v),b=z(p-v);
    if(layer(a)!=group||layer(b)!=group)return 0.;
    float scale=max((group==1?bands.y:bands.z)-center,.00045);
    vec2 delta=(center-vec2(a,b))/scale;
    float stepSize=max(abs(delta.x),abs(delta.y));
    return smoothstep(.002,.05,delta.x+delta.y)*(1.-smoothstep(.10,.35,stepSize));
}
void main(){
    ivec2 p=ivec2(gl_FragCoord.xy);
    vec4 src=texelFetch(finalColor,p,0);
    outputColor=src;
    if(mode==0)return;
    float d=z(p);
    if(mode==1){
        uint v=uint(round(d*16777215.));
        outputColor=vec4(uvec3(v>>16,(v>>8)&255u,v&255u),255)/255.;
        return;
    }
    bool overlay=any(notEqual(src,texelFetch(scene,p,0)));
    bool late=any(notEqual(texelFetch(opaqueColor,p,0),texelFetch(scene,p,0)));
    int group=layer(d);
    if(mode==3){
        outputColor=vec4(overlay?1.:0.,float(group)/3.,late?1.:0.,1.);return;
    }
    if(mode==5)outputColor=vec4(1.);
    if(overlay||group==0||group==3)return;
    vec3 c=src.rgb,lo=c,hi=c,sum=vec3(0.);
    const ivec2 offsets[4]=ivec2[4](ivec2(1,0),ivec2(-1,0),ivec2(0,1),ivec2(0,-1));
    for(int k=0;k<4;k++){
        ivec2 q=p+offsets[k];
        float t=z(q);
        vec3 v=(layer(t)==group&&abs(d-t)<.0015)?rgb(q):c;
        lo=min(lo,v);hi=max(hi,v);sum+=v;
    }
    vec3 sharp=clamp(c+.72*(c-.25*sum),lo,hi);
    float lum=dot(sharp,vec3(.2126,.7152,.0722));
    vec3 tone=sharp*(1.+.16*(1.-lum)*(.74-lum));
    float shade=0.;
    if(!late&&mode!=4){
        int r=max(2,textureSize(scene,0).y/120);
        for(int i=1;i<=2;i++){
            int a=r*i,b=max(1,a*7/10);
            shade+=valley(p,ivec2(a,0),d,group)+valley(p,ivec2(0,a),d,group)
                  +valley(p,ivec2(b,b),d,group)+valley(p,ivec2(-b,b),d,group);
        }
    }
    if(mode==5){outputColor=vec4(vec3(1.-shade/8.),1.);return;}
    outputColor=vec4(clamp(tone*(1.-.0375*shade),0.,1.),src.a);
}
