#include <cstdio>
#include <vector>
extern "C" int rd_bootstrap(const unsigned char*,size_t,char*,size_t);
extern "C" int rd_session_test();
int main(int argc,char** argv){
    if(argc!=2 || rd_session_test()!=0)return 2;
    auto file=std::fopen(argv[1],"rb");
    if(!file)return 3;
    std::vector<unsigned char> lib(7931887);
    if(std::fread(lib.data(),1,lib.size(),file)!=lib.size() || std::fgetc(file)!=EOF)return 4;
    std::fclose(file);
    char report[1024]{};
    int ret=rd_bootstrap(lib.data(),lib.size(),report,sizeof report);
    std::puts(report);return ret;
}
