// Read-only capability check for the proposed Vulkan 1.2 inline-shadow path.
// No device creation, rendering, guest input or changes to the installed app.
#include <vulkan/vulkan_core.h>
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <vector>

static bool inspect(VkPhysicalDevice device){
    VkPhysicalDeviceProperties p{};
    vkGetPhysicalDeviceProperties(device,&p);
    std::printf("gpu=%s api=%u.%u.%u driver=%08x ",p.deviceName,VK_API_VERSION_MAJOR(p.apiVersion),
        VK_API_VERSION_MINOR(p.apiVersion),VK_API_VERSION_PATCH(p.apiVersion),p.driverVersion);
    if(p.apiVersion<VK_API_VERSION_1_2){
        std::puts("candidate=no (probe requires Vulkan 1.2)");
        return true;
    }
    uint32_t n=0;
    if(vkEnumerateDeviceExtensionProperties(device,nullptr,&n,nullptr)!=VK_SUCCESS)return false;
    std::vector<VkExtensionProperties> extensions(n);
    if(vkEnumerateDeviceExtensionProperties(device,nullptr,&n,extensions.data())!=VK_SUCCESS)return false;
    auto has=[&](const char* name){
        return std::any_of(extensions.begin(),extensions.end(),[&](const auto& e){
            return std::strcmp(e.extensionName,name)==0;
        });
    };
    VkPhysicalDeviceFeatures2 f{};
    f.sType=VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2;
    VkPhysicalDeviceBufferDeviceAddressFeatures b{};
    b.sType=VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_BUFFER_DEVICE_ADDRESS_FEATURES;
    f.pNext=&b;
    VkPhysicalDeviceAccelerationStructureFeaturesKHR a{};
    a.sType=VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ACCELERATION_STRUCTURE_FEATURES_KHR;
    if(has(VK_KHR_ACCELERATION_STRUCTURE_EXTENSION_NAME)){a.pNext=f.pNext;f.pNext=&a;}
    VkPhysicalDeviceRayQueryFeaturesKHR q{};
    q.sType=VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_RAY_QUERY_FEATURES_KHR;
    if(has(VK_KHR_RAY_QUERY_EXTENSION_NAME)){q.pNext=f.pNext;f.pNext=&q;}
    vkGetPhysicalDeviceFeatures2(device,&f);
    const bool deferred=has(VK_KHR_DEFERRED_HOST_OPERATIONS_EXTENSION_NAME);
    const bool ok=b.bufferDeviceAddress && a.accelerationStructure && q.rayQuery && deferred;
    std::printf("address=%u accelerationStructure=%u rayQuery=%u deferredHostOps=%d candidate=%s\n",
        b.bufferDeviceAddress,a.accelerationStructure,q.rayQuery,int(deferred),ok?"yes":"no");
    return true;
}

int main(){
    VkApplicationInfo app{};
    app.sType=VK_STRUCTURE_TYPE_APPLICATION_INFO;
    app.pApplicationName="RetroDroid capability check";
    app.apiVersion=VK_API_VERSION_1_2;
    VkInstanceCreateInfo create{};
    create.sType=VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
    create.pApplicationInfo=&app;
    VkInstance instance{};
    auto result=vkCreateInstance(&create,nullptr,&instance);
    if(result!=VK_SUCCESS){std::fprintf(stderr,"Vulkan instance failed (%d)\n",int(result));return 1;}
    uint32_t n=0;
    bool ok=vkEnumeratePhysicalDevices(instance,&n,nullptr)==VK_SUCCESS && n>0;
    std::vector<VkPhysicalDevice> devices(n);
    if(ok)ok=vkEnumeratePhysicalDevices(instance,&n,devices.data())==VK_SUCCESS;
    if(ok)for(uint32_t i=0;i<n;i++)if(!inspect(devices[i]))ok=false;
    vkDestroyInstance(instance,nullptr);
    if(!ok)std::fprintf(stderr,"Incomplete GPU capability query\n");
    return ok?0:2;
}
