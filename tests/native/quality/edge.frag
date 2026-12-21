#version 300 es
precision highp float;
precision highp int;
uniform highp sampler2D finalColor,scene,zbuf;
uniform vec3 bands;
uniform int mode;
out vec4 outputColor;
ivec2 bound(ivec2 p){return clamp(p,ivec2(0),textureSize(scene,0)-1);}
vec3 color(ivec2 p){return texelFetch(scene,bound(p),0).rgb;}
float y(ivec2 p){return dot(color(p),vec3(.299,.587,.114));}
bool skip(ivec2 p){
    float d=texelFetch(zbuf,bound(p),0).r;
    return d<bands.x || d>=bands.z;
}
void main(){
    ivec2 p=ivec2(gl_FragCoord.xy),X=ivec2(1,0),Y=ivec2(0,1);
    vec4 src=texelFetch(finalColor,p,0);
    outputColor=src;
    if(mode==0)return;
    bool overlay=any(notEqual(src,texelFetch(scene,p,0)));
    bool blocked=skip(p);
    if(mode==2){
        outputColor=vec4(overlay?1.:0.,blocked?1.:0.,0.,1.);return;
    }
    if(overlay||blocked)return;
    float c=y(p),l=y(p-X),r=y(p+X),t=y(p+Y),b=y(p-Y);
    float hi=max(c,max(max(l,r),max(t,b))),lo=min(c,min(min(l,r),min(t,b)));
    float span=hi-lo;
    if(span<max(.035,.118*hi))return;
    float tl=y(p-X+Y),tr=y(p+X+Y),bl=y(p-X-Y),br=y(p+X-Y);
    // Pick an edge normal and follow the step along its tangent. Equal
    // samples on an unbroken straight edge should not soften that edge.
    float h=abs(l*2.-tl-bl)+abs(r*2.-tr-br)+2.*abs(2.*c-t-b);
    float v=abs(t*2.-tl-tr)+abs(b*2.-br-bl)+2.*abs(2.*c-l-r);
    ivec2 normal=h>v?Y:X,along=h>v?X:Y;
    float u=y(p+normal),d=y(p-normal);
    if(abs(d-c)>abs(u-c)){normal=-normal;u=d;}
    float contrast=abs(c-u);
    if(contrast<.45*span||skip(p+normal))return;
    float midpoint=.5*(c+u),best=0.;
    for(int s=-1;s<=1;s+=2){
        for(int j=1;j<=5;j++){
            ivec2 q=p+along*(j*s);
            float a=y(q),other=y(q+normal);
            float delta=.5*(a+other)-midpoint;
            if(abs(delta)<.24*contrast)continue;
            if(delta*(c-midpoint)<0.&&abs(a-u)<.55*contrast)
                best=max(best,.44-.075*float(j-1));
            break;
        }
    }
    float amount=best*smoothstep(.03,.13,span);
    outputColor=vec4(mix(src.rgb,color(p+normal),amount),src.a);
}
