#pragma once
#include "cadence.h"
#include "camera_turn.h"
#include "near_pose.h"
#include "vertex_snapshot.h"

// Validated GLES commands only. No guest update is executed during replay.
// RD_FIXED_DRAW adds desktop diagnostics which are excluded from Android.
struct DrawStream {
    using Args=std::array<uint32_t,12>;
    using Matrix=motion::Matrix;
    struct Array { Args args{}; GLuint buffer=0; };
    struct Stream { Array attr; size_t offset=0; std::vector<uint8_t> bytes; };
    VertexSnapshot vertices;
#ifdef RD_FIXED_DRAW
    CaptureBench bench;
#else
    struct RuntimeOptions {
        static constexpr bool legacy=false;
    } bench;
#endif
#ifdef RD_LIVE_DRAW
    const bool auditViews=std::getenv("RD_AUDIT_VIEWS")!=nullptr;
    const bool referenceDraw=std::getenv("RD_LIVE_REFERENCE")!=nullptr;
    std::vector<unsigned> outputBuffer;
    const bool probeWeapon=std::getenv("RD_PROBE_WEAPON")!=nullptr;
    const bool testCuts=std::getenv("RD_SHAKE_CUT")!=nullptr;
    const bool testWalk=std::getenv("RD_WALK_TEST")!=nullptr;
    unsigned walkTicks=0,walkRescued=0,walkBlended=0,walkSplit=0,walkOff=0,walkOffMixed=0,walkSkipped=0;
    unsigned forcedCuts=0,cleanCuts=0,resumedCuts=0,splitViews=0;
    std::vector<unsigned> weaponView,weaponEnd;
    unsigned weaponTick=0,weaponChecks=0,weaponDiffs=0,weaponMoved=0,weaponUnexpected=0;
#endif
    unsigned nearDraws=0;
#ifdef RD_WINDOW_DRAW
    std::array<motion::NearPose,4> poses;
    unsigned poseCount=0,poseViews=0,poseHeld=0;
    unsigned poseMapped=0,poseReordered=0,poseUnknown=0;
    unsigned windowTicks=0,windowMixed=0,windowDouble=0,windowCut=0,windowSkipped=0,windowGuard=0;
    bool unknownNear=false;
    bool walkingTurn=false;
    unsigned windowShake=0;
    unsigned windowOffPose=0;
    std::string rateWindow;
    struct Layout {unsigned position=32,uv=32,normal=32;};
    std::unordered_map<GLuint,Layout> layouts;
    Layout lastLayout;
#endif
    int64_t targetNs=0;
    bool cleared=false;
    unsigned validatedTop=0;
    struct Key {
        GLuint program,element,indices,count,vertex,buffer,target,type;
        uint64_t indexHash;
        bool operator==(const Key&)const=default;
        struct Hash {size_t operator()(const Key& k)const{
            size_t h=k.indexHash;for(auto v:{k.program,k.element,k.indices,k.count,k.vertex,k.buffer,k.target,k.type})h=h*1000003+v;
            return h;
        }};
    };
    struct Command {
        std::string_view op; // references only the static supported command table
        Args a;
        size_t uniformOffset=0;
        std::vector<uint8_t> indices;
        std::vector<Stream> streams;
        GLuint array=0;
#ifdef RD_WINDOW_DRAW
        unsigned nearWvp=0,positionCount=0,pose=0,nearProgram=0,nearTarget=0;
        unsigned meshStart=0,meshBytes=0;
#endif
        bool blend=false;
        unsigned turnIndex=0;
        Matrix prior{};
    };
    std::array<Array,32> arrays{};
    std::unordered_map<GLuint,GLint> wvp;
    struct Sample { Matrix matrix; size_t command; bool ambiguous=false; };
    std::unordered_map<Key,Sample,Key::Hash> history,current;
    std::unordered_map<GLuint,size_t> pending;
    std::vector<Command> list;
    // One reusable arena per in-flight snapshot. Offsets survive growth and
    // ownership transfers without retaining any guest addresses as pointers.
    std::vector<float> uniforms;
    const float* uniform(const Command& cmd)const{
        return uniforms.empty()?nullptr:uniforms.data()+cmd.uniformOffset;
    }
    // A guest often omits state already set by the preceding frame. Replaying
    // from this frame's final state can otherwise invert depth/cull or blending.
    struct Raster {
        std::unordered_map<GLenum,bool> enabled;
        GLenum depth=GL_LESS,src=GL_ONE,dst=GL_ZERO,front=GL_CCW,cull=GL_BACK;
        bool write=true;
        std::array<GLboolean,4> color{1,1,1,1};
        std::array<float,2> range{0,1};
        void track(std::string_view op,const uint32_t* a){
            if(op=="glEnable" || op=="glDisable")enabled[a[0]]=op=="glEnable";
            if(op=="glDepthMask")write=a[0];
            if(op=="glDepthFunc")depth=a[0];
            if(op=="glBlendFunc"){src=a[0];dst=a[1];}
            if(op=="glFrontFace")front=a[0];
            if(op=="glCullFace")cull=a[0];
            if(op=="glColorMask")std::copy_n(a,4,color.begin());
            if(op=="glDepthRangef")range={std::bit_cast<float>(a[0]),std::bit_cast<float>(a[1])};
        }
        void restore(const Raster& end)const{
            for(auto& [cap,on]:end.enabled){
                bool before=enabled.contains(cap)?enabled.at(cap):cap==GL_DITHER;
                if(before!=on){if(before)glEnable(cap);else glDisable(cap);}
            }
            glDepthMask(write);glDepthFunc(depth);glDepthRangef(range[0],range[1]);
            glBlendFunc(src,dst);glFrontFace(front);glCullFace(cull);
            glColorMask(color[0],color[1],color[2],color[3]);
        }
    } raster,entry;
    unsigned first=0,last=0,tick=1,program=0,blendCount=0,skips=0,frames=0,outputs=0,changed=0,identical=0;
    size_t payload=0;
    bool allowed=true;
    std::string reason;
    Cadence timing{90};
    motion::Drag drag;
    struct Arc {size_t command;motion::Turn turn;};
    std::vector<Arc> arcs;
    unsigned turns=0,turnViews=0;
    bool allowTurns=true;
    std::vector<uint32_t> previous;
    unsigned duplicates=0,held=0;
    uint64_t lastNs=0;
    unsigned cuts=0,ambiguous=0,rejected=0,quarantined=0,unexpected=0,originalOnly=0;
    unsigned injectMismatch=0,injectCut=0,injectSkip=0,probe=0,probeRepeats=0;
    bool quarantine=false;
    bool active()const{return first && tick>=first && tick<=last;}
    void skip(const std::string& why){allowed=false;reason=why;}
    bool charge(size_t n){
        if(n>(16u<<20)-payload){skip("capture-budget");return false;}
        payload+=n;return true;
    }
    static const std::string_view* supported(std::string_view op){
        static constexpr std::string_view safe[]={
            "glBindTexture","glBlendFunc","glClear","glClearColor","glClearDepthf","glClearStencil",
            "glDepthMask","glDepthRangef","glDisable","glDisableVertexAttribArray","glDrawArrays",
            "glDrawElements","glEnable","glEnableVertexAttribArray","glUniform1i","glUniform1f",
            "glUniform1fv","glUniform2fv","glUniform3fv","glUniform4fv","glUniformMatrix4fv",
            "glUseProgram","glVertexAttribPointer","glActiveTexture","glBindBuffer","glBindFramebuffer",
            "glColorMask","glDepthFunc","glFrontFace","glTexParameteri","glVertexAttrib4f",
            "glViewport","glScissor","glCullFace","glBlendColor","glBlendEquation","glPolygonOffset"};
        auto it=std::find(std::begin(safe),std::end(safe),op);
        return it==std::end(safe)?nullptr:it;
    }
    bool deferred=false,direct=false;
    unsigned savedBase=0,savedEnd=0,drains=0;
    std::unordered_map<GLuint,size_t> lastProjection;
    // A deferred prefix must reach GL before an operation can consume, change
    // or destroy one of its resources. Keep the old path for offscreen passes.
    template<class G> void drain(G& g){
        if(deferred){
            replay(g,1.f);
            ++drains;
            deferred=false;
        }
        direct=true;
    }
    template<class G> bool deferDraw(G& g,std::string_view op,const uint32_t* a){
#ifdef RD_LIVE_DRAW
        if(referenceDraw)return false;
#endif
        if(!active() || !allowed || direct)return false;
        const bool draw=op=="glDrawElements" || op=="glDrawArrays";
        if(g.framebuffer || (op=="glBindFramebuffer" && a[1]) || (draw && !cleared) ||
           list.size()>=8192 || !supported(op) ||
           (op.starts_with("glUniform") && op.ends_with("fv") &&
            size_t(a[1])*16*sizeof(float)>VertexSnapshot::limit-payload)){
            drain(g);
            return false;
        }
        if(!draw)return false;
        // Perform the normal bounds checks and snapshot mutable client data
        // now. Only the GPU draw is delayed until we know the view count.
        if(op=="glDrawElements")g.elements(a,true);
        else g.validateArrays(a);
        size_t prefix=list.size();
        record(g,op,a,0);
        if(!allowed){
            list.resize(prefix);
            drain(g);
            return false;
        }
        ++g.draws;
        deferred=true;
        return true;
    }
    // Only the projection uniforms differ at the end of a fractional replay.
    // No subsequent view consumes the back buffer on a single-view tick.
    void restoreProjection(){
        for(auto [owner,index]:lastProjection){
            const auto& cmd=list[index];
            if(!cmd.blend)continue;
            glUseProgram(owner);
            glUniformMatrix4fv(cmd.a[0],cmd.a[1],cmd.a[2],uniform(cmd));
        }
        glUseProgram(program);
        if(glGetError()!=GL_NO_ERROR)throw std::runtime_error("restore projection");
    }
    template<class G> void record(G& g,std::string_view op,const uint32_t* a,uint32_t result,
                                  const std::string_view* validated=nullptr){
        if(!first)return;
        if(active() && list.empty() && allowed)entry=raster;
        raster.track(op,a);
        if(op=="glUseProgram")program=a[0];
        if(op=="glGetUniformLocation" && std::strcmp(g.str(a[1]),"WorldViewProjectionMatrix")==0 && int(result)>=0)
            wvp[a[0]]=result;
        if(op=="glDeleteProgram")wvp.erase(a[0]);
#ifdef RD_WINDOW_DRAW
        if(op=="glLinkProgram" || op=="glDeleteProgram")layouts.erase(a[0]);
        if(op=="glGetAttribLocation" && result<arrays.size()){
            std::string_view name=g.str(a[1]);
            auto& layout=layouts[a[0]];
            if(name=="Position" || name=="Vertex")layout.position=result;
            else if(name=="TexCoord0")layout.uv=result;
            else if(name=="Normal")layout.normal=result;
        }
#endif
        if(op=="glVertexAttribPointer"){
            auto& v=arrays.at(a[0]);v.buffer=g.array;std::copy_n(a,12,v.args.begin());
        }
        if(!active() || !allowed || quarantine)return;
        if(!g.framebuffer && op=="glClear" && (a[0]&GL_COLOR_BUFFER_BIT))cleared=true;
#ifdef RD_FIXED_DRAW
        CaptureBench::Measure duration(bench.capture,bench.enabled);
#endif
        if(tick==injectSkip){skip("injected-resource-change");return;}
        if(!validated)validated=supported(op);
        if(!validated){skip(std::string(op));return;}
        if(list.size()>=8192){skip("command-budget");return;}
        auto& cmd=list.emplace_back();cmd.op=*validated;std::copy_n(a,12,cmd.a.begin());
        if(op.starts_with("glUniform") && op.ends_with("fv")){
            bool matrix=op=="glUniformMatrix4fv";
            size_t n=(matrix?16u:unsigned(op[9]-'0'))*size_t(a[1]);
            if(!charge(n*sizeof(float)))return;
            auto v=g.template ptr<float>(a[matrix?3:2],n);
            cmd.uniformOffset=uniforms.size();
            uniforms.insert(uniforms.end(),v,v+n);
            if(matrix && wvp.contains(program) && GLint(a[0])==wvp.at(program)){
#ifdef RD_WINDOW_DRAW
                if(!direct)lastProjection[program]=list.size()-1;
#endif
                pending.erase(program);
                if(a[1]==1 && !a[2])pending[program]=list.size()-1;
            }
        }
        if(op!="glDrawElements" && op!="glDrawArrays")return;
        bool indexed=op=="glDrawElements";
        unsigned top=0;
        if(indexed && !g.element){
            size_t size=g.typeWidth(a[2]),n=size*a[1];
            if(!charge(n))return;
            auto p=g.template ptr<uint8_t>(a[3],n);
            cmd.indices.assign(p,p+n);
            top=bench.legacy?0:validatedTop;
            if(bench.legacy)for(unsigned i=0;i<a[1];++i){
                unsigned j=0;std::memcpy(&j,p+i*size,size);top=std::max(top,j);
            }
        }else if(!indexed && a[2])top=a[1]+a[2]-1;
        cmd.array=g.array;
        std::array<VertexSnapshot::Slice,32> spans;
        size_t raw=0;
        for(size_t i=0;i<arrays.size();++i){
            auto& src=g.attribs[i];
            if(!src.enabled || !src.client)continue;
            auto& attr=arrays[i];
            const size_t n=size_t(top)*src.step+src.width;
            const auto id=cmd.streams.size();
            spans[id]={src.offset,n,id};
            raw+=n;
            auto& stream=cmd.streams.emplace_back();
            stream.attr=attr;
            if(bench.legacy){
                if(!charge(n))return;
                auto p=g.template ptr<uint8_t>(src.offset,n);
                stream.bytes.assign(p,p+n);
            }
        }
#ifdef RD_FIXED_DRAW
        bench.raw+=raw;
#endif
        if(!bench.legacy && !cmd.streams.empty()){
            std::array<size_t,32> offsets;
            size_t prior=vertices.used;
            auto source=[&](uint32_t pos,size_t len){return g.template ptr<uint8_t>(pos,len);};
            if(!vertices.append(spans,cmd.streams.size(),prior+VertexSnapshot::limit-payload,source,offsets)){
                skip("capture-budget");return;
            }
            if(!charge(vertices.used-prior))return;
            for(size_t j=0;j<cmd.streams.size();j++)cmd.streams[j].offset=offsets[j];
#ifdef RD_WINDOW_DRAW
            if(indexed && !g.array && !g.element && !g.framebuffer && a[0]==GL_TRIANGLES &&
               a[2]==GL_UNSIGNED_SHORT && raster.range[1]>0.1001f && vertices.used-prior>=3072){
                auto lo=*std::min_element(offsets.begin(),offsets.begin()+cmd.streams.size());
                if(!(lo&3u)){
                    cmd.meshStart=unsigned(lo);
                    cmd.meshBytes=unsigned(vertices.used-lo);
                }
            }
#endif
            if(probeRepeats){
                for(size_t j=0;j<cmd.streams.size();j++){
                    const auto& s=spans[j];
                    if(std::memcmp(vertices.bytes.data()+offsets[s.id],source(s.address,s.length),s.length))
                        throw std::runtime_error("vertex snapshot mismatch");
                }
            }
        }
        if(!pending.contains(program))return;
        auto id=pending.at(program);
        pending.erase(program);
        if(!indexed || cmd.indices.empty() || a[0]!=GL_TRIANGLES)return;
        unsigned position=0;
#ifdef RD_WINDOW_DRAW
        auto found=layouts.find(program);
        const Layout layout=found==layouts.end()?Layout{}:found->second;
        if(layout.position<arrays.size())position=layout.position;
#endif
        // MC2 renders the first-person layer in the nearest tenth of the
        // depth range. Its skinned vertices already follow the current camera.
        // Moving only their WVP to an earlier camera makes the gun jump.
        // Postprocessing redirects the entire first-person pass to an FBO.
        // Keep skinned hands out of the world matrix vote on both targets.
        if(raster.range[0]==0.f && raster.range[1]>0.f && raster.range[1]<=0.1001f){
            ++nearDraws;
#ifdef RD_WINDOW_DRAW
            // Driver locations are program-specific. Normalize only a proven
            // skinned mesh, preserving each stream's actual GLES attribute ID.
            if(cmd.streams.size()==3 && a[2]==GL_UNSIGNED_SHORT){
                auto findSlot=[&](unsigned slot){
                    for(unsigned i=0;i<3;i++)if(cmd.streams[i].attr.args[0]==slot)return i;
                    return 3u;
                };
                unsigned p=findSlot(layout.position),u=findSlot(layout.uv),n=findSlot(layout.normal);
                if(p>=3 || u>=3 || n>=3 || p==u || u==n || p==n ||
                   cmd.streams[p].attr.args[4]!=24 || cmd.streams[u].attr.args[4]!=32 ||
                   cmd.streams[n].attr.args[4]!=24){
                    if(a[1]>=96){++poseUnknown;unknownNear=true;}
                    return;
                }
                ++poseMapped;
                lastLayout=layout;
                if(p!=0 || u!=1)++poseReordered;
                if(p!=0)std::swap(cmd.streams[0],cmd.streams[p]);
                if(cmd.streams[1].attr.args[0]!=layout.uv)std::swap(cmd.streams[1],cmd.streams[2]);
                cmd.nearWvp=unsigned(id+1);
                cmd.nearProgram=program;
                cmd.nearTarget=g.framebuffer;
                if(top<2048)cmd.positionCount=top+1;
            }
#endif
            return;
        }
        Matrix m;std::copy_n(uniform(list[id]),16,m.begin());
        if(!motion::perspective(m))return;
        // Dynamic client arrays can reuse an address between unrelated draws.
        unsigned n=static_cast<unsigned>(cmd.indices.size());
        Key key{program,g.element,a[3],a[1],arrays[position].args[5],arrays[position].buffer,g.framebuffer,a[2],
                texelFingerprint(cmd.indices.data(),n,1,n)};
        auto [item,unique]=current.emplace(key,Sample{m,id});
        if(!unique){item->second.ambiguous=true;++ambiguous;}
    }
    bool continuousTurn(){
        if(!allowTurns)return false;
#ifdef RD_WINDOW_DRAW
        if(!drag.moving && (!drag.walking() || !poseCount || unknownNear))return false;
#else
        if(!drag.moving)return false;
#endif
        motion::TurnAgreement group;
        for(auto& [key,s]:current){
            auto it=history.find(key);
            if(s.ambiguous || it==history.end() || it->second.ambiguous)continue;
            const auto& old=it->second.matrix;
            motion::Turn turn;
            if(!turn.between(old,s.matrix))return false;
            group.add(turn);
            arcs.push_back({s.command,turn});
            list[s.command].prior=old;
        }
        if(!group.accepts(history.size(),current.size()))return false;
#ifdef RD_WINDOW_DRAW
        if(!drag.moving){
            if(!group.acceptsShake(history.size(),current.size()))return false;
            walkingTurn=true;
        }
#endif
        for(unsigned i=0;i<arcs.size();i++){
            auto& cmd=list[arcs[i].command];
            if(!cmd.blend)++blendCount;
            cmd.blend=true;
            cmd.turnIndex=i+1;
        }
        ++turns;
#ifdef RD_FIXED_DRAW
        if(turns<=8)std::fprintf(stderr,"TURN tick=%u matched=%u\n",tick,group.n);
#endif
        return true;
    }
    bool prepare(){
        motion::Votes votes;
        for(const auto& [key,s]:current){
            auto it=history.find(key);
            if(s.ambiguous || it==history.end() || it->second.ambiguous)continue;
            const auto& old=it->second.matrix;
            auto match=motion::compare(old,s.matrix);
            votes.observe(match);
            if(match==motion::Match::Blend){
                auto& cmd=list[s.command];
                cmd.blend=true;cmd.prior=old;++blendCount;
            }
        }
        if(tick!=injectCut && (!votes.discontinuity(history.size(),current.size()) || continuousTurn()))return true;
        ++cuts;
#ifdef RD_FIXED_DRAW
        if(cuts<=8)std::fprintf(stderr,"CUT tick=%u jumps=%u matched=%u\n",tick,votes.cuts,votes.matched);
#endif
        return false;
    }
    static void point(const Args& a,const void* p){
        glVertexAttribPointer(a[0],a[1],a[2],a[3],a[4],p);
    }
#ifdef RD_FIXED_DRAW
    struct DrawProbe {
        enum class Mode { After, Barrier, Split };
        Mode mode=Mode::After;
        std::unordered_map<unsigned,unsigned> before;
        bool selected()const{return only && ordinal+1==only;}
        unsigned only=0;
        unsigned x=0,y=0,pass=0,ordinal=0,program=0,texture=0,unit=GL_TEXTURE0;
        struct Stage {unsigned draw,command,shader,texture,count; std::unordered_map<unsigned,unsigned> colors;};
        std::vector<Stage> stages;
        void observe(const Command& cmd,unsigned index,bool window){
            auto& a=cmd.a;
            if(cmd.op=="glUseProgram")program=a[0];
            if(cmd.op=="glActiveTexture")unit=a[0];
            if(cmd.op=="glBindTexture" && unit==GL_TEXTURE0)texture=a[1];
            if(cmd.op!="glDrawElements" && cmd.op!="glDrawArrays" && cmd.op!="glClear")return;
            if(cmd.op!="glClear")++ordinal;
            if(!window || (only && (ordinal!=only || cmd.op=="glClear")))return;
            unsigned pixel=0;
            glReadPixels(x,y,1,1,GL_RGBA,GL_UNSIGNED_BYTE,&pixel);
            if(pass==0)stages.push_back({ordinal,index,program,texture,
                cmd.op=="glClear"?0:cmd.op=="glDrawElements"?a[1]:a[2],{}});
            ++stages.at(cursor++).colors[pixel];
        }
        size_t cursor=0;
        void report(){
            if(only && stages.empty())throw std::runtime_error("selected window draw not found");
            if(!before.empty()){
                std::fprintf(stderr,"BEFORE draw=%u variants=%zu",only,before.size());
                for(auto [color,n]:before)std::fprintf(stderr," %08x*%u",color,n);
                std::fprintf(stderr,"\n");
            }
            std::unordered_map<unsigned,unsigned> previous;
            for(auto& s:stages){
                if(s.colors==previous)continue;
                std::fprintf(stderr,"STAGE mode=%s xy=%u,%u draw=%u cmd=%u shader=%u tex0=%u count=%u variants=%zu",
                    mode==Mode::After?"after":mode==Mode::Barrier?"barrier":"split",
                    x,y,s.draw,s.command,s.shader,s.texture,s.count,s.colors.size());
                for(auto [color,n]:s.colors)std::fprintf(stderr," %08x*%u",color,n);
                std::fprintf(stderr,"\n");
                previous=s.colors;
            }
        }
    };
#endif
#if defined(RD_FIXED_DRAW) || defined(RD_LIVE_DRAW)
    // Split only complete, independent client triangles. Leave strips, fans,
    // buffer offsets, incomplete primitives and the guest's draw counter intact.
    const bool splitTriangles=std::getenv("RD_SPLIT_TRIANGLES")!=nullptr;
    static constexpr unsigned batchIndices=384;
    const unsigned splitAbove=[](){
        auto v=std::getenv("RD_SPLIT_ABOVE");
        return v?static_cast<unsigned>(std::clamp(std::strtoul(v,nullptr,10),128ul,4000000ul)):128u;
    }();
    // Optional desktop diagnostic. Submit once at the original draw boundary,
    // never between split chunks. Both guest and replay use this same path.
    const unsigned flushAbove=[](){
        auto v=std::getenv("RD_FLUSH_ABOVE");
        return v?static_cast<unsigned>(std::strtoul(v,nullptr,10)):0u;
    }();
    unsigned flushes=0;
    void elements(const uint32_t* a,const void* data,bool client,unsigned width,bool diagnostic=false){
        if((!diagnostic && (!splitTriangles || a[1]/3<=splitAbove)) || !client || a[0]!=GL_TRIANGLES ||
           a[1]<=batchIndices || a[1]%3){
            glDrawElements(a[0],a[1],a[2],data);
        }else{
            for(unsigned k=0;k<a[1];k+=batchIndices)
                glDrawElements(a[0],std::min(batchIndices,a[1]-k),a[2],
                    static_cast<const uint8_t*>(data)+size_t(k)*width);
        }
        if(flushAbove && a[0]==GL_TRIANGLES && a[1]/3>flushAbove){
            glFlush();
            if(active())++flushes;
        }
    }
#else
    void elements(const uint32_t* a,const void* data,bool,unsigned,bool=false){
        glDrawElements(a[0],a[1],a[2],data);
    }
#endif
    template<class G> void replay(G& g,float alpha
#ifdef RD_FIXED_DRAW
        ,DrawProbe* trace=nullptr
#endif
    ){
#ifdef RD_FIXED_DRAW
        CaptureBench::Measure duration(bench.replay,bench.enabled);
        ++bench.replays;
        if(alpha<1)++bench.blends;
#endif
        entry.restore(raster);
        for(auto& cmd:list){
            const auto& a=cmd.a;
            if(cmd.op=="glUniformMatrix4fv"){
                auto v=uniform(cmd);Matrix mixed;
                if(cmd.blend && alpha<1.f){
                    if(cmd.turnIndex){
                        Matrix endpoint;
                        std::copy_n(v,16,endpoint.begin());
                        mixed=arcs[cmd.turnIndex-1].turn.interpolate(cmd.prior,endpoint,alpha);
                    }else for(int k=0;k<16;k++)mixed[k]=std::lerp(cmd.prior[k],v[k],alpha);
                    v=mixed.data();
                }
                glUniformMatrix4fv(a[0],a[1],a[2],v);
            }else if(cmd.op=="glUniform4fv")glUniform4fv(a[0],a[1],uniform(cmd));
            else if(cmd.op=="glUniform3fv")glUniform3fv(a[0],a[1],uniform(cmd));
            else if(cmd.op=="glUniform2fv")glUniform2fv(a[0],a[1],uniform(cmd));
            else if(cmd.op=="glUniform1fv")glUniform1fv(a[0],a[1],uniform(cmd));
            else if(cmd.op=="glDrawElements" || cmd.op=="glDrawArrays"){
#ifdef RD_FIXED_DRAW
                if(trace && trace->selected() && !g.framebuffer && trace->mode==DrawProbe::Mode::Barrier){
                    unsigned pixel=0;
                    glReadPixels(trace->x,trace->y,1,1,GL_RGBA,GL_UNSIGNED_BYTE,&pixel);
                    ++trace->before[pixel];
                }
#endif
                bool resident=false;
#ifdef RD_WINDOW_DRAW
                if(g.snapshotOnly && cmd.meshBytes && !g.array && !g.element && !cmd.pose){
                    const auto key=(uint64_t(cmd.streams.front().attr.args[5])<<32)|a[3];
                    auto* mesh=g.meshes.find(tick,key,vertices.bytes.data()+cmd.meshStart,
                                             cmd.meshBytes,cmd.indices.data(),cmd.indices.size());
                    if(mesh){
                        glBindBuffer(GL_ARRAY_BUFFER,mesh->ids[0]);
                        for(const auto& s:cmd.streams)
                            point(s.attr.args,reinterpret_cast<void*>(s.offset-cmd.meshStart));
                        glBindBuffer(GL_ARRAY_BUFFER,0);
                        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER,mesh->ids[1]);
                        resident=true;
                    }
                }
#endif
                if(!resident && !cmd.streams.empty()){
                    glBindBuffer(GL_ARRAY_BUFFER,0);
                    for(const auto& s:cmd.streams)
                        point(s.attr.args,bench.legacy?s.bytes.data():vertices.bytes.data()+s.offset);
#ifdef RD_WINDOW_DRAW
                    if(alpha<1.f && cmd.pose)
                        glVertexAttribPointer(cmd.streams[0].attr.args[0],3,GL_FLOAT,GL_FALSE,
                                              sizeof(motion::Vec),poses[cmd.pose-1].output.data());
#endif
                    glBindBuffer(GL_ARRAY_BUFFER,cmd.array);
                }
                if(cmd.op=="glDrawElements"){
                    const void* p=cmd.indices.empty()?reinterpret_cast<void*>(uintptr_t(a[3])):cmd.indices.data();
                    bool changedTex=g.textures.beginDraw(a[0],a[1],a[2],g.element?nullptr:p);
                    bool split=false;
#ifdef RD_FIXED_DRAW
                    split=trace && trace->selected() && trace->mode==DrawProbe::Mode::Split;
#endif
                    elements(a.data(),resident?nullptr:p,!g.element,g.typeWidth(a[2]),split);
                    if(resident)glBindBuffer(GL_ELEMENT_ARRAY_BUFFER,0);
                    if(changedTex)g.textures.endDraw();
#ifdef RD_LIVE_DRAW
                    // At this point both first-person meshes have been drawn.
                    // Audit only the isolated foreground, before world geometry.
                    const bool offProbe=testWalk && tick>=3961 && tick<=4080 && g.framebuffer;
                    if((offProbe || (tick>=4141 && tick<=4440 && probeWeapon && !g.framebuffer)) &&
                       a[1]==828 && cmd.indices.size()==1656 &&
                       texelFingerprint(cmd.indices.data(),1656,1,1656)==0xb04367b367308e01ull){
                        auto& pixels=alpha<1.f?weaponView:weaponEnd;
                        GLint vp[4]={0,0,g.width,g.height};
                        if(offProbe)glGetIntegerv(GL_VIEWPORT,vp);
                        pixels.resize(size_t(vp[2])*vp[3]);
                        glReadPixels(vp[0],vp[1],vp[2],vp[3],GL_RGBA,GL_UNSIGNED_BYTE,pixels.data());
                        if(alpha<1.f)weaponTick=tick;
                        else if(weaponTick==tick){
                            ++weaponChecks;
                            if(cmd.pose)++weaponMoved;
                            if(weaponEnd!=weaponView){
                                ++weaponDiffs;
                                if(!cmd.pose)++weaponUnexpected;
                            }
                        }
                    }
#endif
                }else glDrawArrays(a[0],a[1],a[2]);
            }else g.call(cmd.op,a.data());
#ifdef RD_FIXED_DRAW
            if(trace)trace->observe(cmd,unsigned(&cmd-list.data())+1,!g.framebuffer);
#endif
        }
        if(!g.snapshotOnly){
            glBindBuffer(GL_ARRAY_BUFFER,0);
            for(auto& s:arrays)if(!s.buffer && s.args[5])point(s.args,g.template ptr<uint8_t>(s.args[5]));
            glBindBuffer(GL_ARRAY_BUFFER,g.array);
        }
        if(glGetError()!=GL_NO_ERROR)throw std::runtime_error("GL replay failed");
    }
    void resetCommands(){
#ifdef RD_WINDOW_DRAW
        unknownNear=false;
        walkingTurn=false;
#endif
        deferred=false;direct=false;lastProjection.clear();
        vertices.used=0;
        arcs.clear();pending.clear();current.clear();list.clear();uniforms.clear();
        payload=0;blendCount=0;allowed=true;cleared=false;reason.clear();
    }
    void invalidate(){
#ifdef RD_WINDOW_DRAW
        poseCount=0;
        windowShake=windowOffPose=0;
        windowTicks=windowMixed=windowDouble=windowCut=windowSkipped=windowGuard=0;
        rateWindow.clear();
#endif
        history.clear();drag={};timing=Cadence(90);
        resetCommands();
    }
    // A manual 60 Hz interval still tracks persistent guest bindings so the
    // next 90 Hz interval can start with fresh camera history.
    void liveMode(bool enabled){
        if(!first)first=1;
        if(bool(last)!=enabled)invalidate();
        last=enabled?UINT32_MAX:0;
    }
    template<class G> void present(G& g,int leadNs,bool mixed){
        auto* live=g.live;
        if(!live->view(live->user,leadNs,mixed,tick,targetNs))return;
#ifdef RD_LIVE_DRAW
        if(auditViews && ((tick>=3301 && tick<=3480) || (tick>=3801 && tick<=4440))){
            outputBuffer.resize(size_t(g.width)*g.height);
            glReadPixels(0,0,g.width,g.height,GL_RGBA,GL_UNSIGNED_BYTE,outputBuffer.data());
            auto hash=texelFingerprint(reinterpret_cast<const uint8_t*>(outputBuffer.data()),g.width*4,g.height,g.width*4);
            std::fprintf(stderr,"PIX tick=%u mixed=%d lead=%d hash=%llx\n",tick,int(mixed),leadNs,(unsigned long long)hash);
        }
#endif
        if(live->window && !eglSwapBuffers(g.display,g.surface))
            throw std::runtime_error("EGL presentation");
        ++outputs;
        live->view(live->user,-1,mixed,tick,targetNs);
    }
#ifdef RD_WINDOW_DRAW
    // Even an original-only camera cut supplies the starting pose for the
    // NEXT interval. Never draw a fractional world with endpoint-only hands.
    bool prepareNear(float alpha){
        unsigned n=0;
        std::array<Command*,4> draws{};
        bool ok=!unknownNear;
        for(auto& cmd:list)if(cmd.nearWvp){
            if(n==poses.size()){poseCount=0;return false;}
            auto& pose=poses[n];
            if(n>=poseCount)pose.valid=false;
            draws[n++]=&cmd;
            // Only the observed interleaved float3 position/normal layout.
            // Reject a whole layer on a missing mesh or a weapon/LOD change.
            if(!cmd.positionCount || cmd.streams.size()!=3){pose.valid=false;ok=false;continue;}
            const auto& pos=cmd.streams[0];
            const auto& uv=cmd.streams[1].attr.args;
            const auto& normal=cmd.streams[2];
            const auto& attr=pos.attr.args;
            if(attr[1]!=3 || attr[2]!=GL_FLOAT || attr[4]!=24 ||
               uv[1]!=2 || uv[2]!=GL_FLOAT || uv[4]!=32 ||
               normal.attr.args[1]!=3 || normal.attr.args[2]!=GL_FLOAT || normal.offset!=pos.offset+12 ||
               pos.offset+24ull*(cmd.positionCount-1)+12>vertices.used){
                pose.valid=false;ok=false;continue;
            }
            Matrix m;
            std::copy_n(uniform(list[cmd.nearWvp-1]),16,m.begin());
            unsigned len=unsigned(cmd.indices.size());
            auto hash=texelFingerprint(cmd.indices.data(),len,1,len);
            ok&=pose.sample({hash,cmd.nearProgram,uv[5],cmd.a[1],cmd.nearTarget},m,
                            vertices.bytes.data()+pos.offset,cmd.positionCount,alpha);
        }
        ok&=n==poseCount;
        poseCount=n;
        if(!n || (n==1 && draws[0]->a[1]<96))return !unknownNear;
        if(!ok)return false;
        for(unsigned i=0;i<n;i++)draws[i]->pose=i+1;
        if(draws[0]->nearTarget)++windowOffPose;
        ++poseViews;
        return true;
    }
    template<class G> void finishWindow(G& g){
        // After a swap the window's color and depth contents can be lost.
        // Only replay a complete scene. A second view needs a full rebuild.
        const bool captured=active() && allowed && !list.empty() && !g.framebuffer && cleared;
        const auto batch=timing.advance();
#ifdef RD_LIVE_DRAW
        // Pick ticks with a weapon on the default framebuffer on both sides
        // of each discontinuity. Postprocessing intervals differ at 4K.
        const bool force=testCuts && (g.width==3840 ?
            (tick==4286 || tick==4294 || tick==4298 || tick==4306 || tick==4327 || tick==4343 || tick==4384) :
            (tick==4236 || tick==4251 || tick==4271 || tick==4296 || tick==4310 || tick==4343 || tick==4384));
        if(force){injectCut=tick;++forcedCuts;}
        const auto beforePose=poseViews;
        // Desktop fixture only. Rotate recorded world projections, keeping
        // their actual depth mapping. Never touch guest state or input time.
        const bool impulse=testWalk && tick>=3961 && tick<=4080;
        if(impulse){
            float angle=0.055f*std::sin((tick-3960)*1.87f);
            float c=std::cos(angle),s=std::sin(angle);
            for(auto& item:current){
                auto& sample=item.second;
                auto& m=sample.matrix;
                motion::CameraBasis cam;
                if(!cam.extract(m))continue;
                for(int i=0;i<16;i+=4){
                    float x=m[i]/cam.scale[0],z=m[i+3];
                    m[i]=cam.scale[0]*(c*x-s*z);
                    m[i+3]=s*x+c*z;
                    m[i+2]+=cam.depth*(m[i+3]-z);
                }
                std::copy(m.begin(),m.end(),uniforms.begin()+list[sample.command].uniformOffset);
            }
        }
#endif
        const bool continuous=captured && prepare();
        const bool requested=continuous && blendCount;
        const auto priorViews=poseViews;
        const bool ready=captured && prepareNear(requested?batch.views[0].alpha():1.f) &&
            (!walkingTurn || poseViews!=priorViews);
        if(!captured)poseCount=0;
        const bool blend=requested && ready;
        if(requested && !ready){++poseHeld;++windowGuard;}
#ifdef RD_LIVE_DRAW
        if(force && captured && !continuous && !blend && poseCount)++cleanCuts;
        if(testCuts && injectCut && tick==injectCut+1 && blend && beforePose!=poseViews)++resumedCuts;
        if(blend && poseCount>=2 && beforePose==poseViews)++splitViews;
        if(impulse){
            walkTicks+=drag.walking() && !drag.moving;
            walkRescued+=walkingTurn && blend;
            walkBlended+=blend;
            unsigned paired=0,off=0;
            for(const auto& cmd:list)if(cmd.nearWvp && (cmd.a[1]==1155 || cmd.a[1]==828)){
                paired+=cmd.pose!=0;
                off+=cmd.nearTarget!=0;
            }
            walkOff+=off==2;
            walkSkipped+=!captured;
            walkOffMixed+=off==2 && paired==2 && blend;
            walkSplit+=blend && (beforePose==poseViews || paired!=2);
        }
#endif
        if(active()){
            windowShake+=blend && walkingTurn;
            windowMixed+=blend;
            windowDouble+=blend && batch.count==2;
            windowCut+=captured && !continuous;
            windowSkipped+=!captured;
            if(++windowTicks==120){
                rateWindow="\nplan end="+std::to_string(tick)+" steps=120 views="+std::to_string(120+windowDouble)+
                    " mixed="+std::to_string(windowMixed)+" cuts="+std::to_string(windowCut)+
                    " skipped="+std::to_string(windowSkipped)+" still="+std::to_string(120-windowMixed-windowCut-windowSkipped-windowGuard)+
                    " poseGuard="+std::to_string(windowGuard)+" walkShake="+std::to_string(windowShake)+
                    " offPose="+std::to_string(windowOffPose);
                windowShake=windowOffPose=0;
                windowTicks=windowMixed=windowDouble=windowCut=windowSkipped=windowGuard=0;
            }
        }
        if(blend){
            if(deferred)++savedBase;
            const auto& slot=batch.views[0];
            replay(g,slot.alpha());
            if(!arcs.empty())++turnViews;
            // Offsets are relative to this simulation tick's end deadline.
            const auto end=timing.ticks*1000000000ull/Cadence::simulation;
            present(g,int(end-slot.timeNs),true);
            bool needEnd=batch.count==2 || !deferred;
#ifdef RD_LIVE_DRAW
            // Diagnostic readbacks compare original endpoints, independently
            // of which views were actually submitted.
            needEnd|=tick==g.live->auditEnd || (probeWeapon && tick>=4141 && tick<=4440) ||
                (testWalk && tick>=3961 && tick<=4080);
#endif
            if(needEnd)replay(g,1.f);
            else {restoreProjection();++savedEnd;}
            if(batch.count==2)present(g,0,false);
        }else{
            if(active() && !captured)++skips;
            ++originalOnly;
            if(deferred)replay(g,1.f);
            present(g,0,false);
            // A held view lands at the tick boundary. Restart the 3:2 cadence
            // there, otherwise the next view can be only 5.56 ms away.
            timing=Cadence(90);
        }
        history.clear();
        if(captured)history.swap(current);
#ifdef RD_LIVE_DRAW
        if(tick==g.live->auditEnd){
            // The simulation thread logs shots during the burst. Report at
            // the last tick so its audio messages cannot split these records.
            if(testWalk)std::fprintf(stderr,"WALK held=%u rescued=%u mixed=%u split=%u off=%u offMixed=%u skipped=%u\n",
                walkTicks,walkRescued,walkBlended,walkSplit,walkOff,walkOffMixed,walkSkipped);
            if(testCuts)std::fprintf(stderr,"SHAKE forced=%u original=%u resumed=%u split=%u\n",
                forcedCuts,cleanCuts,resumedCuts,splitViews);
            std::fprintf(stderr,"TRIM base=%u end=%u drains=%u\n",savedBase,savedEnd,drains);
            std::fprintf(stderr,"POSE views=%u held=%u mapped=%u reordered=%u unknown=%u slots=%u/%u/%u\n",
                poseViews,poseHeld,poseMapped,poseReordered,poseUnknown,lastLayout.position,lastLayout.uv,lastLayout.normal);
        }
        if((probeWeapon && tick==4440) || (testWalk && tick==g.live->auditEnd))
            std::fprintf(stderr,"FORE checks=%u diffs=%u moved=%u unexpected=%u poses=%u held=%u\n",weaponChecks,weaponDiffs,weaponMoved,weaponUnexpected,poseViews,poseHeld);
#endif
        resetCommands();++tick;
    }
#endif
};
