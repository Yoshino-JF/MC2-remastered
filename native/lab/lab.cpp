#include <jni.h>
#include <vector>
#include <cstdio>
extern "C" int rd_bootstrap(const unsigned char*,size_t,char*,size_t);
extern "C" int rd_session_test();

extern "C" JNIEXPORT jstring JNICALL
Java_local_retrodroid_lab_Lab_check(JNIEnv* env,jclass,jbyteArray elf) {
    char report[1024]{};
    try {
        if(!elf){
            const int code=rd_session_test();
            if(code)std::snprintf(report,sizeof(report),"FAIL CPU session %d",code);
            else std::snprintf(report,sizeof(report),"PASS ARM64 / Thumb / A32 / HLE");
        }else{
            const auto n=env->GetArrayLength(elf);
            if(n!=7931887)return env->NewStringUTF("FAIL ELF size");
            std::vector<unsigned char> buffer(n);
            env->GetByteArrayRegion(elf,0,n,reinterpret_cast<jbyte*>(buffer.data()));
            if(env->ExceptionCheck())return nullptr;
            if(rd_bootstrap(buffer.data(),buffer.size(),report,sizeof(report)) && !report[0])
                std::snprintf(report,sizeof(report),"FAIL engine");
        }
    }catch(...){return env->NewStringUTF("FAIL native exception");}
    // Keep diagnostics ASCII even if a guest symbol has a non-ASCII name.
    for(char& ch:report)if(static_cast<unsigned char>(ch)>126)ch='?';
    return env->NewStringUTF(report);
}
