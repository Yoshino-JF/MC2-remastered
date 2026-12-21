// Disposable, offscreen Android test. No game data, swapchain or installed app.
#include <vulkan/vulkan.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <vector>
#define CHECK(x) do{ VkResult status=(x);if(status!=VK_SUCCESS){std::fprintf(stderr,"%s: %d\n",#x,status);std::exit(2);} }while(0)
static void require(bool ok,const char* msg){if(!ok){std::fprintf(stderr,"FAIL %s\n",msg);std::exit(3);}}
struct Point {float x,y,z,m;};
struct Box {float x,y,z,X,Y,Z;};
std::vector<Point> verts;
std::vector<Box> boxes;
void box(float x,float y,float z,float X,float Y,float Z,float m){
    boxes.push_back({x,y,z,X,Y,Z});
    for(int i:{0,1,3,0,3,2,4,6,7,4,7,5,0,2,6,0,6,4,1,5,7,1,7,3,0,4,5,0,5,1,2,3,7,2,7,6})
        verts.push_back({(i&1)?X:x,(i&2)?Y:y,(i&4)?Z:z,m});
}
void yard(){
    box(-7,-.3,-5,7,0,24,0);
    box(-48,-2.2,-12,48,-2,60,6);
    for(int side:{-1,1}){
        float x=side*5.1f;
        for(int k=-2;k<25;k+=2)box(x,0,k,x+.092f,1.13f,k+.09f,1);
        for(float h:{.55f,1.09f})box(x,h,-3,x+.08f,h+.066f,24,1);
        for(int k=0;k<24;k+=6){
            box(x-.14,0,k,x+.14,5.5,k+.28,2);
            box(x-.26,0,k-.1,x+.26,.34,k+.38,5);
            box(x-.18,1.4,k-.02,x+.18,1.68,k+.3,1);
        }
    }
    for(int k=0;k<=18;k+=6)box(-5.3,5.22,k,5.3,5.54,k+.29,2);
    for(int k=0;k<43;k++){
        float z=k*.56f-4.f;
        box(-5.2,5.56,z,5.16,5.69,z+.128f,5);
    }
    for(float x:{-4.65f,-2.3f,.08f,2.38f,4.83f})box(x,5.0,-4,x+.13,5.23,19.8,2);
    for(int i=0;i<6;i++){
        float x=(i%2==0)?-4.66f:2.31f,z=1.8f+i*3.12f;
        float h=(i%3==0)?2.6f:1.8f;
        box(x,.08,z,x+2.21,h,z+3.48,i%2?4:3);
        for(int j=0;j<12;j++)box(x+.11+j*.178,.15,z-.037,x+.173+j*.178,h-.08,z,i%2?4:3);
        for(float j:{0.f,2.12f})box(x+j,0,z-.061,x+j+.105,h+.03,z+3.52,2);
        for(float j:{.025f,h-.09f})box(x-.01,j,z-.06,x+2.23,j+.1,z+3.55,2);
        for(float j:{.36f,1.82f})box(x+j,.21,z-.085,x+j+.038,h-.2,z-.04,5);
    }
    for(int i=0;i<4;i++){
        float x=2.47f+(i%2)*1.15f,z=.2f+(i/2)*1.06f;
        box(x,.02,z,x+1.06,1.05,z+1,5);
        for(float s:{.12f,.87f})box(x+s,0,z-.02,x+s+.055,1.07,z+1.02,2);
    }
    for(int j=0;j<17;j++){
        float x=j*3.f-24.f;
        box(x,-3,30+j%3,x+2.88f,3+(j*13)%8,35,2);
    }
}
// Independent slab intersection oracle for the fixed ground samples.
bool reference(float x,float z,float sx){
    for(auto b:boxes){
        float lo=std::max({(b.x-x)/sx,b.y-.003f,(z-b.Z)/.55f,.002f/std::sqrt(1+sx*sx+.55f*.55f)});
        float hi=std::min({(b.X-x)/sx,b.Y-.003f,(z-b.z)/.55f});
        if(hi>lo)return true;
    }
    return false;
}
VkDevice dev;
VkPhysicalDeviceMemoryProperties mem;
struct Buffer{VkBuffer b; VkDeviceMemory m; VkDeviceAddress addr; void* host;};
std::vector<Buffer> buffers;
Buffer alloc(VkDeviceSize bytes,VkBufferUsageFlags flags,bool host=false){
    Buffer a{};
    VkBufferCreateInfo ci{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    ci.size=bytes;ci.usage=flags|VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT;
    CHECK(vkCreateBuffer(dev,&ci,nullptr,&a.b));
    VkMemoryRequirements req;vkGetBufferMemoryRequirements(dev,a.b,&req);
    VkMemoryPropertyFlags want=host?VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT:VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT;
    uint32_t i=0;
    while(i<mem.memoryTypeCount&&(!(req.memoryTypeBits&(1u<<i))||(mem.memoryTypes[i].propertyFlags&want)!=want))i++;
    require(i<mem.memoryTypeCount,"memory type");
    VkMemoryAllocateFlagsInfo af{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_FLAGS_INFO};
    af.flags=VK_MEMORY_ALLOCATE_DEVICE_ADDRESS_BIT;
    VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,&af,req.size,i};
    CHECK(vkAllocateMemory(dev,&ai,nullptr,&a.m));CHECK(vkBindBufferMemory(dev,a.b,a.m,0));
    VkBufferDeviceAddressInfo ba{VK_STRUCTURE_TYPE_BUFFER_DEVICE_ADDRESS_INFO,nullptr,a.b};
    auto getAddress=reinterpret_cast<PFN_vkGetBufferDeviceAddress>(vkGetDeviceProcAddr(dev,"vkGetBufferDeviceAddress"));
    require(getAddress,"vkGetBufferDeviceAddress");
    a.addr=getAddress(dev,&ba);require(a.addr,"BDA");
    if(host)CHECK(vkMapMemory(dev,a.m,0,bytes,0,&a.host));
    buffers.push_back(a);return a;
}
int main(){
    VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO};
    app.apiVersion=VK_API_VERSION_1_2;app.pApplicationName="OfflineShadowProbe";
    VkInstanceCreateInfo ic{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};ic.pApplicationInfo=&app;
    VkInstance inst;CHECK(vkCreateInstance(&ic,nullptr,&inst));
    uint32_t n=0;CHECK(vkEnumeratePhysicalDevices(inst,&n,nullptr));require(n>0,"GPU");
    std::vector<VkPhysicalDevice> devices(n);CHECK(vkEnumeratePhysicalDevices(inst,&n,devices.data()));
    auto gpu=devices[0];vkGetPhysicalDeviceMemoryProperties(gpu,&mem);
    VkPhysicalDeviceAccelerationStructurePropertiesKHR limits{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ACCELERATION_STRUCTURE_PROPERTIES_KHR};
    VkPhysicalDeviceProperties2 props{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2,&limits};
    vkGetPhysicalDeviceProperties2(gpu,&props);
    require(props.properties.apiVersion>=VK_API_VERSION_1_2,"Vulkan 1.2");
    vkGetPhysicalDeviceQueueFamilyProperties(gpu,&n,nullptr);
    std::vector<VkQueueFamilyProperties> families(n);vkGetPhysicalDeviceQueueFamilyProperties(gpu,&n,families.data());
    uint32_t family=0;
    while(family<n&&(!(families[family].queueFlags&VK_QUEUE_COMPUTE_BIT)||!families[family].timestampValidBits))family++;
    require(family<n,"compute timestamps");
    float priority=1.f;
    VkDeviceQueueCreateInfo qc{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO,nullptr,0,family,1,&priority};
    const char* exts[]={"VK_KHR_ray_query","VK_KHR_acceleration_structure","VK_KHR_deferred_host_operations"};
    VkPhysicalDeviceBufferDeviceAddressFeatures addr{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_BUFFER_DEVICE_ADDRESS_FEATURES,nullptr,VK_TRUE};
    VkPhysicalDeviceAccelerationStructureFeaturesKHR as{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ACCELERATION_STRUCTURE_FEATURES_KHR,&addr,VK_TRUE};
    VkPhysicalDeviceRayQueryFeaturesKHR ray{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_RAY_QUERY_FEATURES_KHR,&as,VK_TRUE};
    VkDeviceCreateInfo dc{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO,&ray};
    dc.queueCreateInfoCount=1;dc.pQueueCreateInfos=&qc;dc.enabledExtensionCount=3;dc.ppEnabledExtensionNames=exts;
    CHECK(vkCreateDevice(gpu,&dc,nullptr,&dev));
#define LOAD(name) auto name=reinterpret_cast<PFN_##name>(vkGetDeviceProcAddr(dev,#name));require(name,#name)
    LOAD(vkCreateAccelerationStructureKHR);LOAD(vkGetAccelerationStructureBuildSizesKHR);
    LOAD(vkCmdBuildAccelerationStructuresKHR);LOAD(vkGetAccelerationStructureDeviceAddressKHR);
    LOAD(vkDestroyAccelerationStructureKHR);
    VkQueue queue;vkGetDeviceQueue(dev,family,0,&queue);
    VkCommandPoolCreateInfo cp{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO,nullptr,VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT,family};
    VkCommandPool pool;CHECK(vkCreateCommandPool(dev,&cp,nullptr,&pool));
    VkCommandBufferAllocateInfo ca{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,nullptr,pool,VK_COMMAND_BUFFER_LEVEL_PRIMARY,1};
    VkCommandBuffer cmd;CHECK(vkAllocateCommandBuffers(dev,&ca,&cmd));
    auto begin=[&](){VkCommandBufferBeginInfo b{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};CHECK(vkBeginCommandBuffer(cmd,&b));};
    auto submit=[&](){
        CHECK(vkEndCommandBuffer(cmd));VkSubmitInfo s{VK_STRUCTURE_TYPE_SUBMIT_INFO};
        s.commandBufferCount=1;s.pCommandBuffers=&cmd;CHECK(vkQueueSubmit(queue,1,&s,VK_NULL_HANDLE));CHECK(vkQueueWaitIdle(queue));
    };
    auto barrier=[&](VkPipelineStageFlags src,VkPipelineStageFlags dst,VkAccessFlags from,VkAccessFlags to){
        VkMemoryBarrier m{VK_STRUCTURE_TYPE_MEMORY_BARRIER,nullptr,from,to};
        vkCmdPipelineBarrier(cmd,src,dst,0,1,&m,0,nullptr,0,nullptr);
    };
    auto build=[&](VkAccelerationStructureGeometryKHR& geom,uint32_t count,VkAccelerationStructureTypeKHR type){
        VkAccelerationStructureBuildGeometryInfoKHR info{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_GEOMETRY_INFO_KHR};
        info.type=type;info.flags=VK_BUILD_ACCELERATION_STRUCTURE_PREFER_FAST_TRACE_BIT_KHR;
        info.mode=VK_BUILD_ACCELERATION_STRUCTURE_MODE_BUILD_KHR;info.geometryCount=1;info.pGeometries=&geom;
        VkAccelerationStructureBuildSizesInfoKHR sizes{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_SIZES_INFO_KHR};
        vkGetAccelerationStructureBuildSizesKHR(dev,VK_ACCELERATION_STRUCTURE_BUILD_TYPE_DEVICE_KHR,&info,&count,&sizes);
        auto data=alloc(sizes.accelerationStructureSize,VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_STORAGE_BIT_KHR);
        VkAccelerationStructureCreateInfoKHR ci{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_CREATE_INFO_KHR};
        ci.buffer=data.b;ci.type=type;ci.size=sizes.accelerationStructureSize;
        CHECK(vkCreateAccelerationStructureKHR(dev,&ci,nullptr,&info.dstAccelerationStructure));
        VkDeviceSize align=limits.minAccelerationStructureScratchOffsetAlignment;
        auto scratch=alloc(sizes.buildScratchSize+align,VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
        info.scratchData.deviceAddress=(scratch.addr+align-1)&~(align-1);
        VkAccelerationStructureBuildRangeInfoKHR range{count,0,0,0};auto r=&range;
        vkCmdBuildAccelerationStructuresKHR(cmd,1,&info,&r);
        barrier(VK_PIPELINE_STAGE_ACCELERATION_STRUCTURE_BUILD_BIT_KHR,VK_PIPELINE_STAGE_ACCELERATION_STRUCTURE_BUILD_BIT_KHR|VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                VK_ACCESS_ACCELERATION_STRUCTURE_WRITE_BIT_KHR,VK_ACCESS_ACCELERATION_STRUCTURE_READ_BIT_KHR);
        return info.dstAccelerationStructure;
    };
    yard();
    constexpr auto input=VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_BUILD_INPUT_READ_ONLY_BIT_KHR;
    auto vb=alloc(verts.size()*sizeof(Point),input|VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,true);
    std::copy(verts.begin(),verts.end(),static_cast<Point*>(vb.host));
    VkAccelerationStructureGeometryKHR geo{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_KHR};
    geo.geometryType=VK_GEOMETRY_TYPE_TRIANGLES_KHR;geo.flags=VK_GEOMETRY_OPAQUE_BIT_KHR;
    auto& triangles=geo.geometry.triangles;
    triangles.sType=VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_TRIANGLES_DATA_KHR;
    triangles.vertexFormat=VK_FORMAT_R32G32B32_SFLOAT;triangles.vertexStride=sizeof(Point);triangles.maxVertex=verts.size()-1;
    triangles.vertexData.deviceAddress=vb.addr;triangles.indexType=VK_INDEX_TYPE_NONE_KHR;
    begin();
    auto blas=build(geo,verts.size()/3,VK_ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL_KHR);
    VkAccelerationStructureDeviceAddressInfoKHR ad{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_DEVICE_ADDRESS_INFO_KHR,nullptr,blas};
    VkAccelerationStructureInstanceKHR instance{};
    for(int j=0;j<3;j++)instance.transform.matrix[j][j]=1;
    instance.mask=255;instance.accelerationStructureReference=vkGetAccelerationStructureDeviceAddressKHR(dev,&ad);
    auto ib=alloc(sizeof(instance),input,true);
    *static_cast<VkAccelerationStructureInstanceKHR*>(ib.host)=instance;
    VkAccelerationStructureGeometryKHR top{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_KHR};
    top.geometryType=VK_GEOMETRY_TYPE_INSTANCES_KHR;
    top.geometry.instances.sType=VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_INSTANCES_DATA_KHR;
    top.geometry.instances.data.deviceAddress=ib.addr;
    auto tlas=build(top,1,VK_ACCELERATION_STRUCTURE_TYPE_TOP_LEVEL_KHR);
    submit();
    constexpr uint32_t W=2436,H=1120;
    auto result=alloc(W*H*4,VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,true);
    auto pixels=static_cast<uint32_t*>(result.host);
    constexpr auto storage=VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    constexpr auto accel=VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR;
    constexpr auto cs=VK_SHADER_STAGE_COMPUTE_BIT;
    VkDescriptorSetLayoutBinding bindings[]={{0,accel,1,cs,nullptr},{1,storage,1,cs,nullptr},{2,storage,1,cs,nullptr}};
    VkDescriptorSetLayoutCreateInfo lc{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO,nullptr,0,3,bindings};
    VkDescriptorSetLayout layout;CHECK(vkCreateDescriptorSetLayout(dev,&lc,nullptr,&layout));
    VkDescriptorPoolSize counts[]={{accel,1},{storage,2}};
    VkDescriptorPoolCreateInfo dp{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO,nullptr,0,1,2,counts};
    VkDescriptorPool desc;CHECK(vkCreateDescriptorPool(dev,&dp,nullptr,&desc));
    VkDescriptorSetAllocateInfo da{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO,nullptr,desc,1,&layout};
    VkDescriptorSet set;CHECK(vkAllocateDescriptorSets(dev,&da,&set));
    VkWriteDescriptorSetAccelerationStructureKHR aw{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET_ACCELERATION_STRUCTURE_KHR,nullptr,1,&tlas};
    VkDescriptorBufferInfo outBuf{result.b,0,VK_WHOLE_SIZE},inBuf{vb.b,0,VK_WHOLE_SIZE};
    VkWriteDescriptorSet writes[]={
        {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,&aw,set,0,0,1,accel},
        {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,nullptr,set,1,0,1,storage,nullptr,&outBuf},
        {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,nullptr,set,2,0,1,storage,nullptr,&inBuf}};
    vkUpdateDescriptorSets(dev,3,writes,0,nullptr);
    FILE* fp=fopen("shadow.spv","rb");require(fp,"shader file");
    fseek(fp,0,SEEK_END);long len=ftell(fp);rewind(fp);require(len>0&&len<1048576&&len%4==0,"shader size");
    std::vector<uint32_t> spv(len/4);require(fread(spv.data(),4,spv.size(),fp)==spv.size(),"shader read");fclose(fp);
    VkShaderModuleCreateInfo sm{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO,nullptr,0,size_t(len),spv.data()};
    VkShaderModule module;CHECK(vkCreateShaderModule(dev,&sm,nullptr,&module));
    struct Params {uint32_t w,h,mode;float angle;};
    VkPushConstantRange pc{cs,0,sizeof(Params)};
    VkPipelineLayoutCreateInfo pl{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO,nullptr,0,1,&layout,1,&pc};
    VkPipelineLayout pipeLayout;CHECK(vkCreatePipelineLayout(dev,&pl,nullptr,&pipeLayout));
    VkComputePipelineCreateInfo cc{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
    cc.stage={VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,nullptr,0,cs,module,"main",nullptr};
    cc.layout=pipeLayout;
    VkPipeline pipe;CHECK(vkCreateComputePipelines(dev,VK_NULL_HANDLE,1,&cc,nullptr,&pipe));
    VkQueryPoolCreateInfo qcInfo{VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO,nullptr,0,VK_QUERY_TYPE_TIMESTAMP,2};
    VkQueryPool times;CHECK(vkCreateQueryPool(dev,&qcInfo,nullptr,&times));
    uint32_t bits=families[family].timestampValidBits;
    uint64_t mask=~uint64_t(0)>>(64-bits);
    auto run=[&](Params params){
        begin();
        vkCmdResetQueryPool(cmd,times,0,2);
        vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_COMPUTE,pipe);
        vkCmdBindDescriptorSets(cmd,VK_PIPELINE_BIND_POINT_COMPUTE,pipeLayout,0,1,&set,0,nullptr);
        vkCmdPushConstants(cmd,pipeLayout,cs,0,sizeof(params),&params);
        vkCmdWriteTimestamp(cmd,VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,times,0);
        vkCmdDispatch(cmd,(params.w+7)/8,(params.h+7)/8,1);
        vkCmdWriteTimestamp(cmd,VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT,times,1);
        barrier(VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,VK_PIPELINE_STAGE_HOST_BIT,VK_ACCESS_SHADER_WRITE_BIT,VK_ACCESS_HOST_READ_BIT);
        submit();
        uint64_t data[2];
        CHECK(vkGetQueryPoolResults(dev,times,0,2,sizeof(data),data,8,VK_QUERY_RESULT_64_BIT|VK_QUERY_RESULT_WAIT_BIT));
        return double((data[1]-data[0])&mask)*props.properties.limits.timestampPeriod*1.e-6;
    };
    printf("GPU=%s triangles=%zu boxes=%zu timestampPeriodNs=%.5f bits=%u\n",props.properties.deviceName,verts.size()/3,boxes.size(),props.properties.limits.timestampPeriod,bits);
    constexpr float sun=.55f;
    for(uint32_t divisor:{4u,2u,1u}){
        uint32_t w=W/divisor,h=H/divisor;
        std::vector<double> ms;
        for(int k=-6;k<32;k++){
            double t=run({w,h,0,sun+.002f*float(k%6)});
            if(k>=0)ms.push_back(t);
        }
        std::sort(ms.begin(),ms.end());
        run({w,h,0,sun});
        int total=0,miss=0,blocked=0;
        for(uint32_t j=5;j<h;j+=13)for(uint32_t i=4;i<w;i+=17){
            bool expect=reference((i+.5f)/w*12-6,(j+.5f)/h*18,sun);
            total++;blocked+=expect;
            if(pixels[j*w+i]!=uint32_t(expect))miss++;
        }
        printf("shadow %ux%u rays=%u GPU_ms median=%.4f p95=%.4f min=%.4f max=%.4f checked=%d occluded=%d mismatch=%d\n",
            w,h,w*h,(ms[15]+ms[16])*.5,ms[30],ms[0],ms[31],total,blocked,miss);
        require(ms[0]>0&&blocked>0&&blocked<total&&miss*1000<=total,"shadow validation");
    }
    constexpr uint32_t pw=1280,ph=720;
    for(uint32_t mode:{1u,2u}){
        run({pw,ph,mode,sun});
        FILE* out=fopen(mode==1?"off.rgba":"on.rgba","wb");require(out,"render file");
        require(fwrite(pixels,4,pw*ph,out)==pw*ph,"write");fclose(out);
    }
    vkDestroyQueryPool(dev,times,nullptr);vkDestroyPipeline(dev,pipe,nullptr);
    vkDestroyShaderModule(dev,module,nullptr);vkDestroyPipelineLayout(dev,pipeLayout,nullptr);
    vkDestroyDescriptorPool(dev,desc,nullptr);vkDestroyDescriptorSetLayout(dev,layout,nullptr);
    vkDestroyAccelerationStructureKHR(dev,tlas,nullptr);vkDestroyAccelerationStructureKHR(dev,blas,nullptr);
    for(auto b:buffers){
        if(b.host)vkUnmapMemory(dev,b.m);
        vkDestroyBuffer(dev,b.b,nullptr);vkFreeMemory(dev,b.m,nullptr);
    }
    vkDestroyCommandPool(dev,pool,nullptr);vkDestroyDevice(dev,nullptr);vkDestroyInstance(inst,nullptr);
    puts("PASS device ray queries and CPU reference");
}
