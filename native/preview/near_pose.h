#pragma once
#include "camera_turn.h"
#include <vector>
#include <cstring>

namespace motion {
// Client positions already include skinning and the motion of the view model.
// Preserve the old endpoint in camera space. Correct only the position stream
// for the fractional draw, using the current WVP for both position and depth.
struct NearPose {
    struct Identity {
        uint64_t indices;
        uint32_t program,uv,count,target=0;
        bool operator==(const Identity&)const=default;
    };
    Identity last{};
    Vec scale{};
    std::vector<Vec> prior,output;
    bool valid=false;
    static Vec cameraPoint(const CameraBasis& cam,Vec pos){
        Vec p;
        for(unsigned i=0;i<3;i++)p[i]=dot(cam.basis[i],pos)+cam.offset[i];
        return p;
    }
    bool sample(Identity key,const Matrix& m,const uint8_t* src,unsigned n,float alpha){
        CameraBasis camera;
        if(n==0 || n>2048 || !camera.extract(m)){
            valid=false;
            return false;
        }
        bool match=valid && key==last && n==prior.size() && alpha>0.f && alpha<1.f;
        for(int i=0;i<3;i++)match&=std::abs(scale[i]/camera.scale[i]-1.f)<0.001f;
        scale=camera.scale;
        last=key;
        prior.resize(n);output.resize(n);
        valid=true;
        for(unsigned j=0;j<n;j++){
            Vec p;
            std::memcpy(p.data(),src+24*j,12);
            auto now=cameraPoint(camera,p);
            if(match){
                Vec delta;
                for(int k=0;k<3;k++)delta[k]=prior[j][k]-now[k];
                float bound=std::clamp(std::abs(now[2])*0.45f,4.f,24.f);
                if(!(dot(delta,delta)<=bound*bound))match=false;
                for(int k=0;k<3;k++){
                    float shift=0;
                    for(int i=0;i<3;i++)shift+=camera.basis[i][k]*delta[i];
                    output[j][k]=p[k]+(1.f-alpha)*shift;
                }
            }
            prior[j]=now;
        }
        return match;
    }
};
}
