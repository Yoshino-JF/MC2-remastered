#pragma once
#include <cerrno>
#include <cstdio>
#include <vector>
#include <cstdint>
inline bool readInput(std::vector<uint8_t>& bytes){
    for(size_t got=0;got<bytes.size();){
        errno=0;
        got+=std::fread(bytes.data()+got,1,bytes.size()-got,stdin);
        if(got==bytes.size())return true;
        if(!std::ferror(stdin) || (errno!=EINTR && errno!=EAGAIN))return false;
        std::clearerr(stdin);
    }
    return false;
}
