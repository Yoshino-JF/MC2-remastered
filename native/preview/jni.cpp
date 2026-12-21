#include <jni.h>
#include <android/native_window_jni.h>
#include <memory>
#include "live.h"
#include <stdexcept>
#include <vector>
#include <cstdint>
#include <cstdio>
extern "C" int render_preview(const uint8_t*,size_t,const uint8_t*,size_t,uint32_t,uint32_t*,char*,size_t);

extern "C" JNIEXPORT jstring JNICALL
Java_local_retrodroid_lab_Preview_render(JNIEnv* e,jclass,jbyteArray elf,jobject input,jintArray result){
    const auto n=e->GetArrayLength(elf);
    auto* data=static_cast<uint8_t*>(e->GetDirectBufferAddress(input));
    const auto len=e->GetDirectBufferCapacity(input);
    if(n!=7931887 || !data || len<=0 || len>320*1024*1024 || e->GetArrayLength(result)!=800*480)
        return e->NewStringUTF("FAIL input");
    try{
        std::vector<uint8_t> lib(n);
        e->GetByteArrayRegion(elf,0,n,reinterpret_cast<jbyte*>(lib.data()));
        if(e->ExceptionCheck())return nullptr;
        std::vector<uint32_t> pixels(800*480);
        char report[768]{};
        if(!render_preview(lib.data(),lib.size(),data,len,72,pixels.data(),report,sizeof report)){
            e->SetIntArrayRegion(result,0,pixels.size(),reinterpret_cast<const jint*>(pixels.data()));
            if(e->ExceptionCheck())return nullptr;
        }
        for(auto& c:report)if(static_cast<uint8_t>(c)>126)c='?';
        return e->NewStringUTF(report);
    }catch(...){return e->NewStringUTF("FAIL native allocation");}
}

namespace {
struct Input {
    JNIEnv* env; jobject session; jmethodID next,status,resume;
    jlong swapNs=-1;
#ifdef RD_HUD_CONTROLS
    const Live* live=nullptr;
    jmethodID saveSizes=nullptr,bounds=nullptr;
    uint64_t lastWeapon=0,lastStick=0;
#endif
};
void swapTime(void* ptr,int64_t duration){static_cast<Input*>(ptr)->swapNs=duration;}
int awaitResume(void* ptr){
    auto& in=*static_cast<Input*>(ptr);
    auto ok=in.env->CallBooleanMethod(in.session,in.resume);
    return in.env->ExceptionCheck()?-1:(ok?1:0);
}
void updateStatus(void* ptr,const char* text){
    auto& in=*static_cast<Input*>(ptr);
    jstring s=in.env->NewStringUTF(text);
    if(!s)return;
    in.env->CallVoidMethod(in.session,in.status,s);
    in.env->DeleteLocalRef(s);
}
struct Path {
    JNIEnv* env; jstring path; const char* bytes;
    Path(JNIEnv* e,jstring p):env(e),path(p),bytes(e->GetStringUTFChars(p,nullptr)){}
    ~Path(){if(bytes)env->ReleaseStringUTFChars(path,bytes);}
};
int pollFrame(void* ptr,uint32_t completed,uint32_t* clock,uint64_t* event,uint32_t guard){
    auto& in=*static_cast<Input*>(ptr);
#ifdef RD_HUD_CONTROLS
    if(in.bounds && (in.lastWeapon!=in.live->weaponBounds || in.lastStick!=in.live->stickBounds)){
        in.lastWeapon=in.live->weaponBounds;in.lastStick=in.live->stickBounds;
        in.env->CallVoidMethod(in.session,in.bounds,jlong(in.lastWeapon),jlong(in.lastStick));
        if(in.env->ExceptionCheck())return -1;
    }
#endif
    jlong packet=in.env->CallLongMethod(in.session,in.next,static_cast<jint>(completed),static_cast<jint>(guard),in.swapNs
#ifdef RD_HUD_CONTROLS
        ,static_cast<jboolean>(in.live && in.live->weaponGesture)
#endif
    );
    in.swapNs=-1;
    if(in.env->ExceptionCheck())return -1;
    if(packet==-1)return 0;
    if(packet==-2)return 3;
    *clock=0; // Rust owns the continuous clock, Java paces buffer submissions.
    *event=static_cast<uint64_t>(packet);
    return 2;
}
}
extern "C" JNIEXPORT jstring JNICALL
Java_local_retrodroid_lab_LiveMenu_runWindow(JNIEnv* e,jobject self,jbyteArray elf,jobject input,jobject surface,jstring dir,jint w,jint h,jboolean text,jstring textures
#ifdef RD_HUD_CONTROLS
    ,jint customControls
#endif
){
    if(!validSurface(w,h))return e->NewStringUTF("FAIL render size");
    auto n=e->GetArrayLength(elf);
    auto* data=static_cast<uint8_t*>(e->GetDirectBufferAddress(input));
    auto len=e->GetDirectBufferCapacity(input);
    if(n!=7931887 || !data || len<=0 || len>320*1024*1024 || !surface)return e->NewStringUTF("FAIL input");
    Path path(e,dir);
    if(!path.bytes)return nullptr;
    Path pack(e,textures);
    if(!pack.bytes)return nullptr;
    auto cls=e->GetObjectClass(self);
#ifdef RD_HUD_CONTROLS
    constexpr auto nextSignature="(IIJZ)J";
#else
    constexpr auto nextSignature="(IIJ)J";
#endif
    Input in{e,self,e->GetMethodID(cls,"nextFrame",nextSignature),e->GetMethodID(cls,"sessionStatus","(Ljava/lang/String;)V"),
             e->GetMethodID(cls,"awaitResume","()Z")};
    if(!in.next || !in.status || !in.resume)return nullptr;
    std::unique_ptr<ANativeWindow,decltype(&ANativeWindow_release)> window(
        ANativeWindow_fromSurface(e,surface),ANativeWindow_release);
    if(e->ExceptionCheck())return nullptr;
    if(!window || ANativeWindow_setBuffersGeometry(window.get(),w,h,WINDOW_FORMAT_RGBA_8888))
        return e->NewStringUTF("FAIL native window");
    try{
        std::vector<uint8_t> lib(n);
        e->GetByteArrayRegion(elf,0,n,reinterpret_cast<jbyte*>(lib.data()));
        if(e->ExceptionCheck())return nullptr;
        char report[768]{};
        Live live{window.get(),&in,pollFrame,path.bytes,updateStatus,w,h,text==JNI_TRUE,pack.bytes};
#ifdef RD_HUD_CONTROLS
        live.customControls=customControls>=1 && customControls<=5?unsigned(customControls):0;
        in.live=&live;
        if(live.customControls==5){
            auto get=e->GetMethodID(cls,"buttonSizes","()J");
            if(!get)return nullptr;
            in.saveSizes=e->GetMethodID(cls,"saveButtonSizes","(J)V");
            if(!in.saveSizes)return nullptr;
            in.bounds=e->GetMethodID(cls,"controlBounds","(JJ)V");
            if(!in.bounds)return nullptr;
            live.buttonSizes=e->CallLongMethod(self,get);
            if(e->ExceptionCheck())return nullptr;
            live.saveButtonSizes=[](void* ptr,uint64_t value){
                auto& input=*static_cast<Input*>(ptr);
                input.env->CallVoidMethod(input.session,input.saveSizes,static_cast<jlong>(value));
            };
        }
#endif
        live.resume=awaitResume;
        live.swapTime=swapTime;
        render_session(lib.data(),lib.size(),data,len,0,nullptr,0,report,sizeof report,&live);
        if(e->ExceptionCheck())return nullptr;
        for(auto& c:report)if(static_cast<uint8_t>(c)>126)c='?';
        return e->NewStringUTF(report);
    }catch(...){return e->NewStringUTF("FAIL native allocation");}
}

extern "C" int rd_profile(const char*,uint8_t*,size_t);
extern "C" JNIEXPORT jbyteArray JNICALL
Java_local_retrodroid_lab_Preview_transferSave(JNIEnv* e,jclass,jstring dir,jbyteArray input){
    Path path(e,dir);
    if(!path.bytes)return nullptr;
    constexpr int cap=1024*1024;
    const auto size=input?e->GetArrayLength(input):0;
    if(input && (size<=0 || size>cap))return nullptr;
    std::unique_ptr<uint8_t[]> data(new(std::nothrow) uint8_t[cap]);
    if(!data)return nullptr;
    if(input)e->GetByteArrayRegion(input,0,size,reinterpret_cast<jbyte*>(data.get()));
    if(e->ExceptionCheck())return nullptr;
    int n=rd_profile(path.bytes,data.get(),size);
    if(n<0 || n>cap)return nullptr;
    auto result=e->NewByteArray(n);
    if(result && n)e->SetByteArrayRegion(result,0,n,reinterpret_cast<jbyte*>(data.get()));
    return result;
}
