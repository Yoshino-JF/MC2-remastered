#pragma once
// Desktop diagnostics only. Never export texture pixels or vertex buffers.
// RD_DRAW_FRAMES is a comma-separated list of 1-based frame numbers.
struct DrawStudy
#ifdef RD_HUD_STUDY
    : HudControls
#endif
{
    struct Image { unsigned w,h; uint64_t hash; };
#ifndef RD_HUD_STUDY
    struct Stream { unsigned buffer,type,n,norm; };
    std::array<Stream,32> streams{};
#endif
    std::unordered_map<unsigned,Image> images;
    std::unordered_map<unsigned,std::vector<uint8_t>> buffers;
    std::vector<unsigned> targets;
    std::vector<unsigned> before,after;
    unsigned frame=1;
    DrawStudy(){
#ifdef RD_HUD_STUDY
        layout.enabled=std::getenv("RD_HUD_LAYOUT")!=nullptr;
        audit=layout.enabled && std::getenv("RD_HUD_AUDIT")!=nullptr;
#endif
        auto p=std::getenv("RD_DRAW_FRAMES");
        while(p && *p){
            char* end=nullptr;
            auto n=std::strtoul(p,&end,10);
            if(!n || end==p || targets.size()>=20)break;
            targets.push_back(n);
            if(*end!=',')break;
            p=end+1;
        }
    }
    bool enabled()const{
#ifdef RD_HUD_STUDY
        if(audit)return true;
#endif
        return !targets.empty();
    }
    bool selected()const{return std::find(targets.begin(),targets.end(),frame)!=targets.end();}
    void upload(unsigned w,unsigned h,uint64_t key,bool base){
        GLint id=0;glGetIntegerv(GL_TEXTURE_BINDING_2D,&id);
        if(base)images[id]={w,h,key};else images.erase(id);
    }
    void data(unsigned id,unsigned size,const uint8_t* bytes){
        if(!id || size>16*1024*1024){buffers.erase(id);return;}
        auto& dst=buffers[id];
        dst.assign(size,0);
        if(bytes && size)std::memcpy(dst.data(),bytes,size);
    }
    void sub(unsigned id,unsigned start,unsigned size,const uint8_t* bytes){
        auto it=buffers.find(id);
        if(it!=buffers.end() && size && uint64_t(start)+size<=it->second.size())
            std::memcpy(it->second.data()+start,bytes,size);
    }
    const uint8_t* lookup(unsigned id,const uint8_t* memory,uint64_t pos,uint64_t length)const{
        if(!id)return pos && pos+length<=capacity?memory+pos:nullptr;
        auto it=buffers.find(id);
        return it!=buffers.end() && pos+length<=it->second.size()?it->second.data()+pos:nullptr;
    }
    void read(std::vector<unsigned>& dst,int w,int h){
        dst.resize(w*h);
        GLint align=0;glGetIntegerv(GL_PACK_ALIGNMENT,&align);
        glPixelStorei(GL_PACK_ALIGNMENT,1);
        glReadPixels(0,0,w,h,GL_RGBA,GL_UNSIGNED_BYTE,dst.data());
        glPixelStorei(GL_PACK_ALIGNMENT,align);
    }
    // Mark texel centers inside the UV triangles. The union excludes empty atlas
    // space and overlapping islands. It is independent of visibility and mip choice.
    using Point=std::array<double,2>;
    static void cover(std::vector<unsigned char>& mask,unsigned w,unsigned h,Point a,Point b,Point c){
        for(auto p:{&a,&b,&c}){
            (*p)[0]*=w;(*p)[1]*=h;
        }
        if(a[1]>b[1])std::swap(a,b);
        if(b[1]>c[1])std::swap(b,c);
        if(a[1]>b[1])std::swap(a,b);
        auto edge=[](Point p,Point q,double y){
            return p[0]+(q[0]-p[0])*((y-p[1])/(q[1]-p[1]));
        };
        auto first=[](double x,int end){
            int i=int(std::clamp(x,0.,double(end)));
            return i+int(i+0.5<x && i<end);
        };
        for(int row=first(a[1],h);row<first(c[1],h);row++){
            double y=row+0.5;
            auto left=edge(a,c,y),right=y<b[1]?edge(a,b,y):edge(b,c,y);
            if(left>right)std::swap(left,right);
            std::fill(mask.begin()+row*w+first(left,w),mask.begin()+row*w+first(right,w),1);
        }
    }
#ifdef RD_HUD_STUDY
    bool audit=false;
    unsigned verified=0;
    void reportBindings()const{
        std::fprintf(stderr,"HUD_BIND enabled=%d audit=%d candidates=%u atlas=%u extraLookups=%u updates=%u hints=%u hashes=%u bytes=%llu verified=%u transforms=%u\n",
            int(layout.enabled),int(audit),candidates,matched,lookups,updates,hints,hashes,
            (unsigned long long)hashedBytes,verified,transforms);
    }
    void replace(const TexturePack& textures,bool match){
        auto id=bindings.bound(textures.activeUnit()-GL_TEXTURE0,textures.bound2DZero());
        if(audit){
            GLint actual=0;
            glGetIntegerv(GL_TEXTURE_BINDING_2D,&actual);
            if(unsigned(actual)!=id)throw std::runtime_error("HUD upload binding mismatch");
        }
        HudControls::replace(textures,match);
    }
    void identify(const TexturePack& textures,uint64_t key,uint64_t bytes){
        ++hashes;hashedBytes+=bytes;
        replace(textures,key==HudBindings::atlas);
    }
    void verifyDraw(const TexturePack& textures,bool eligible){
        GLint active=0,tex=0,program=0;
        glGetIntegerv(GL_ACTIVE_TEXTURE,&active);
        glActiveTexture(GL_TEXTURE0);
        glGetIntegerv(GL_TEXTURE_BINDING_2D,&tex);
        glActiveTexture(active);
        glGetIntegerv(GL_CURRENT_PROGRAM,&program);
        auto it=images.find(tex);
        bool actual=it!=images.end() && it->second.hash==HudBindings::atlas &&
            it->second.w==2048 && it->second.h==2048;
        if(unsigned(active)!=textures.activeUnit() || unsigned(tex)!=textures.bound2DZero() ||
           unsigned(program)!=bindings.current || actual!=eligible)
            throw std::runtime_error("HUD draw binding mismatch");
        ++verified;
    }
    template<class State> bool drawGroup(State& gl,const uint32_t* a){
        auto beforeCandidates=candidates,beforeMatches=matched,beforeFire=fireDraws,beforeStick=stickDraws;
        bool changed=HudControls::drawGroup(gl,a);
        if(audit && candidates!=beforeCandidates){
            verifyDraw(gl.textures,bindings.matches(gl.textures.bound2DZero()));
            if(matched!=beforeMatches){
                auto [pos,uv]=bindings.locations.at(bindings.current);
                if(pos!=glGetAttribLocation(bindings.current,"Vertex") ||
                   uv!=glGetAttribLocation(bindings.current,"TexCoord0"))
                    throw std::runtime_error("HUD attribute mismatch");
            }
        }
        if(changed && selected()){
            if(beforeFire!=fireDraws)std::fprintf(stderr,"HUD_LAYOUT %u parts=4\n",frame);
            if(beforeStick!=stickDraws)std::fprintf(stderr,"HUD_STICK %u parts=%u\n",frame,stickParts);
        }
        return changed;
    }
    // Numeric bounds only. A single client-side batch can contain unrelated
    // controls and labels. Never log its vertices or write into guest memory.
    template<class State> void hud(State& gl,const uint32_t* a,GLint prog,Image image){
        if(a[0]!=GL_TRIANGLES || !a[2] || a[2]>6144 || a[2]%6 || !image.hash)return;
        GLint pos=glGetAttribLocation(prog,"Vertex"),uv=glGetAttribLocation(prog,"TexCoord0");
        auto valid=[&](GLint k,unsigned n){
            return k>=0 && k<32 && gl.attribs[k].enabled && gl.attribs[k].client &&
                streams[k].type==GL_FLOAT && streams[k].n==n && gl.attribs[k].step==24;
        };
        if(!valid(pos,3) || !valid(uv,2))return;
        for(unsigned j=0;j<a[2];j+=6){
            float lo[4]={1e8f,1e8f,1e8f,1e8f},hi[4]={-1e8f,-1e8f,-1e8f,-1e8f};
            for(unsigned v=0;v<6;v++){
                for(unsigned d=0;d<4;d++){
                    const auto& attr=gl.attribs[d<2?pos:uv];
                    auto src=lookup(0,gl.memory,attr.offset+uint64_t(a[1]+j+v)*attr.step+(d%2)*4,4);
                    if(!src)return;
                    float val;
                    std::memcpy(&val,src,4);
                    if(!(val>=-1e6f && val<=1e6f))return;
                    if(d>=2)val*=float(d==2?image.w:image.h);
                    lo[d]=std::min(lo[d],val);hi[d]=std::max(hi[d],val);
                }
            }
            std::fprintf(stderr,"HUD_BOX %u %u %ux%u %016llx xy=%.6g,%.6g,%.6g,%.6g uv=%.6g,%.6g,%.6g,%.6g\n",
                frame,gl.draws,gl.logicalW,gl.logicalH,(unsigned long long)image.hash,
                lo[0],lo[1],hi[0],hi[1],lo[2],lo[3],hi[2],hi[3]);
        }
    }
#endif
    template<class State> void inspect(State& gl,const uint32_t* a,bool indexed){
        const int w=gl.width,h=gl.height;
        read(after,w,h);
        int x0=w,x1=-1,y0=h,y1=-1,n=0;
        for(int y=0;y<h;y++)for(int x=0;x<w;x++){
            int i=(h-1-y)*w+x;
            if(!((before[i]^after[i])&0x00ffffff))continue;
            n++;x0=std::min(x0,x);x1=std::max(x1,x);y0=std::min(y0,y);y1=std::max(y1,y);
        }
        if(!n)return;
        GLint prog=0,count=0,active=0;
        glGetIntegerv(GL_CURRENT_PROGRAM,&prog);
        glGetIntegerv(GL_ACTIVE_TEXTURE,&active);
        unsigned vertices=indexed?a[1]:a[2];
        std::fprintf(stderr,"DRAW %u %u p%d mode=%u n=%u area=%d rect=%d,%d,%d,%d",frame,gl.draws,prog,a[0],vertices,n,x0,y0,x1,y1);
        glGetProgramiv(prog,GL_ACTIVE_UNIFORMS,&count);
        char name[256]{};
        GLenum type=0;GLint size=0;
        Image primary{};
        for(int i=0;i<count;i++){
            glGetActiveUniform(prog,i,sizeof name,nullptr,&size,&type,name);
            if(type!=GL_SAMPLER_2D || size!=1)continue;
            GLint unit=0,tex=0,loc=glGetUniformLocation(prog,name);
            if(loc<0)continue;
            glGetUniformiv(prog,loc,&unit);
            glActiveTexture(GL_TEXTURE0+unit);
            glGetIntegerv(GL_TEXTURE_BINDING_2D,&tex);
            auto it=images.find(tex);
            if(it==images.end()){std::fprintf(stderr," %s=dynamic",name);continue;}
            auto& im=it->second;
            if(unit==0)primary=im;
            std::fprintf(stderr," %s=%ux%u/%016llx",name,im.w,im.h,(unsigned long long)im.hash);
        }
        glActiveTexture(active);
        if(indexed && vertices<10000){
            unsigned bytes=gl.typeWidth(a[2])*vertices;
            auto src=lookup(gl.element,gl.memory,a[3],bytes);
            if(src)std::fprintf(stderr," ib=%u/%x/%u/%016llx",gl.element,a[2],a[3],
                (unsigned long long)texelFingerprint(src,bytes,1,bytes));
        }
        glGetProgramiv(prog,GL_ACTIVE_ATTRIBUTES,&count);
        for(int i=0;i<count;i++){
            glGetActiveAttrib(prog,i,sizeof name,nullptr,&size,&type,name);
            GLint k=glGetAttribLocation(prog,name);
            if(k<0 || k>=32 || !gl.attribs[k].enabled)continue;
            auto s=streams[k];auto v=gl.attribs[k];
            std::fprintf(stderr," %s=%u/%x/%u",name,s.n,s.type,s.norm);
            if(s.n!=2 || vertices>200000)continue;
            std::fprintf(stderr," uvbuf=%d/%u/%u/%u",k,s.buffer,v.offset,v.step);
            unsigned ib=indexed?gl.typeWidth(a[2]):0;
            auto indices=indexed?lookup(gl.element,gl.memory,a[3],uint64_t(vertices)*ib):nullptr;
            if(indexed && !indices)continue;
            double lo[2]={1e10,1e10},hi[2]={-1e10,-1e10};
            bool raster=std::string_view(name)=="TexCoord0" && a[0]==GL_TRIANGLES &&
                primary.w && primary.h && primary.w<=2048 && primary.h<=2048;
            std::vector<unsigned char> mask;
            if(raster)mask.resize(primary.w*primary.h);
            Point triangle[3]{};
            bool ok=true;
            for(unsigned j=0;j<vertices && ok;j++){
                unsigned idx=indexed?0:a[1]+j;
                if(indexed)std::memcpy(&idx,indices+j*ib,ib);
                auto p=lookup(s.buffer,gl.memory,v.offset+uint64_t(idx)*v.step,v.width);
                if(!p){ok=false;break;}
                for(int d=0;d<2;d++){
                    double value=0;
                    if(s.type==GL_FLOAT){float val;std::memcpy(&val,p+4*d,4);value=val;}
                    else if(s.type==GL_SHORT){int16_t val;std::memcpy(&val,p+2*d,2);value=val/(s.norm?32767.:1.);}
                    else if(s.type==GL_UNSIGNED_SHORT){uint16_t val;std::memcpy(&val,p+2*d,2);value=val/(s.norm?65535.:1.);}
                    else {ok=false;break;}
                    if(!(value>=-0.01 && value<=1.01))raster=false;
                    triangle[j%3][d]=value;
                    lo[d]=std::min(lo[d],value);hi[d]=std::max(hi[d],value);
                }
                if(ok && raster && j%3==2)
                    cover(mask,primary.w,primary.h,triangle[0],triangle[1],triangle[2]);
            }
            if(ok)std::fprintf(stderr,"[%.5g,%.5g,%.5g,%.5g]",lo[0],lo[1],hi[0],hi[1]);
            if(ok && raster)std::fprintf(stderr," uvTexels=%u",unsigned(std::count(mask.begin(),mask.end(),1)));
#ifdef RD_UV_AUDIT
            // Compare coverage and relative indices without exporting vertices or images.
            if(ok && raster && indexed && ib==2 && primary.hash==0x8f7bc4e3c3923cfdull && vertices){
                std::vector<uint16_t> local(vertices);
                std::memcpy(local.data(),indices,vertices*2);
                unsigned base=*std::min_element(local.begin(),local.end());
                for(auto& value:local)value-=base;
                auto relative=texelFingerprint(reinterpret_cast<const uint8_t*>(local.data()),vertices*2,1,vertices*2);
                auto coverage=texelFingerprint(mask.data(),primary.w,primary.h,primary.w);
                std::fprintf(stderr," uvBase=%u uvRelative=%016llx uvMask=%016llx",base,
                    (unsigned long long)relative,(unsigned long long)coverage);
            }
#endif
        }
        std::fprintf(stderr,"\n");
#ifdef RD_HUD_STUDY
        if(!indexed)hud(gl,a,prog,primary);
#endif
    }
};
