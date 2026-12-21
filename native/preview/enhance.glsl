// GLES 3 fragment functions. scene is the pre-UI color. The caller supplies
// bound(), color(), skip() and a protected-pixel early out before applying.
uniform highp sampler2D grade;
uniform vec4 tuning; // sharp strength, grade mix, bright threshold, bloom gain

// A 16^3 cube stored as 16 adjacent 16x16 RGBA8 strips. The two rows of
// strips contain the selected preset and an identity cube for verification.
vec3 lookupColor(vec3 c,bool identity){
    vec3 t=clamp(c,0.,1.)*15.;
    float z=floor(t.b);
    vec2 uv=(t.rg+vec2(16.*z,identity?16.:0.)+.5)/vec2(256.,32.);
    vec2 next=uv+vec2(z<15.?1./16.:0.,0.);
    return mix(texture(grade,uv).rgb,texture(grade,next).rgb,fract(t.b));
}
float luma(vec3 c){return dot(c,vec3(.299,.587,.114));}
vec3 neighbor(ivec2 q,vec3 fallback){return skip(q)?fallback:color(q);}
vec3 localDetail(ivec2 p,vec3 c){
    ivec2 x=ivec2(1,0),v=ivec2(0,1);
    vec3 l=neighbor(p-x,c),r=neighbor(p+x,c),t=neighbor(p-v,c),b=neighbor(p+v,c);
    vec3 lo=min(c,min(min(l,r),min(t,b))),hi=max(c,max(max(l,r),max(t,b)));
    float contrast=luma(hi-lo);
    float gain=smoothstep(.005,.045,contrast)*(1.-smoothstep(.18,.60,contrast));
    float delta=luma(c-.25*(l+r+t+b))*gain*tuning.x;
    return clamp(c+clamp(delta,-.045,.045),lo-.012,hi+.012);
}
vec3 bright(ivec2 q){
    if(skip(q))return vec3(0.);
    vec3 s=color(q);
    float peak=max(s.r,max(s.g,s.b));
    return s*s*smoothstep(tuning.z,min(1.,tuning.z+.28),peak);
}
vec3 glow(ivec2 p){
    // Compact, resolution-relative soft-knee bloom for an LDR scene.
    float scale=max(.5,float(textureSize(scene,0).y)/720.);
    vec3 sum=vec3(0.);
    for(int ring=0;ring<3;ring++){
        int d=max(1,int(scale*float(2<<ring)+.5));
        int a=max(1,int(.707*float(d)+.5));
        ivec2 x=ivec2(d,0),v=ivec2(0,d),u=ivec2(a,a),w=ivec2(a,-a);
        vec3 layer=bright(p+x)+bright(p-x)+bright(p+v)+bright(p-v)
                  +bright(p+u)+bright(p-u)+bright(p+w)+bright(p-w);
        sum+=layer*(ring==0?.50:ring==1?.32:.18);
    }
    return sum*.125*tuning.w;
}
// A low sample-count AA option. Only soften corners on contrasting edges.
vec3 liteEdge(ivec2 p,vec3 c){
    ivec2 x=ivec2(1,0),v=ivec2(0,1);
    vec3 l=neighbor(p-x,c),r=neighbor(p+x,c),t=neighbor(p-v,c),b=neighbor(p+v,c);
    vec4 d=vec4(luma(l),luma(r),luma(t),luma(b))-luma(c);
    float gx=max(abs(d.x),abs(d.y)),gy=max(abs(d.z),abs(d.w));
    float corner=min(gx,gy),span=max(gx,gy);
    if(corner<max(.035,span*.34))return c;
    float dx=abs(d.x)>abs(d.y)?d.x:d.y,dy=abs(d.z)>abs(d.w)?d.z:d.w;
    if(dx*dy<=0.||abs(d.x+d.y+d.z+d.w)>2.6*span)return c;
    return mix(c,.5*((abs(d.x)>abs(d.y)?l:r)+(abs(d.z)>abs(d.w)?t:b)),
               .31*smoothstep(.035,.16,corner));
}
vec3 enhanced(ivec2 p,vec3 c,int flags){
    if((flags&64)!=0)return lookupColor(c,true);
    if((flags&32)!=0)c=liteEdge(p,c);
    if((flags&4)!=0)c=localDetail(p,c);
    if((flags&16)!=0)c+=(1.-c)*glow(p);
    if((flags&8)!=0)c=mix(c,lookupColor(c,false),tuning.y);
    return clamp(c,0.,1.);
}
