#include <vulkan/vulkan.h>
#include <stdlib.h>

static void vulkan_report(Report *r) {
    line(r, "\nVulkan devices (enumeration, not a compute benchmark)\n");
    const VkApplicationInfo app = {
        .sType=VK_STRUCTURE_TYPE_APPLICATION_INFO, .pApplicationName="Pixel NNAPI Probe",
        .apiVersion=VK_API_VERSION_1_0
    };
    const VkInstanceCreateInfo ci = {
        .sType=VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO, .pApplicationInfo=&app
    };
    VkInstance inst=VK_NULL_HANDLE;
    VkResult rc=vkCreateInstance(&ci,NULL,&inst);
    if(rc!=VK_SUCCESS) { line(r,"  vkCreateInstance failed: %d\n",(int)rc); return; }
    uint32_t count=0;
    rc=vkEnumeratePhysicalDevices(inst,&count,NULL);
    if(rc!=VK_SUCCESS || !count) {
        line(r,"  No physical devices (status %d, count %u)\n",(int)rc,count);
        vkDestroyInstance(inst,NULL);
        return;
    }
    VkPhysicalDevice *devices=calloc(count,sizeof *devices);
    if(!devices) { line(r,"  Allocation failed\n"); vkDestroyInstance(inst,NULL); return; }
    rc=vkEnumeratePhysicalDevices(inst,&count,devices);
    if(rc==VK_SUCCESS || rc==VK_INCOMPLETE) {
        for(uint32_t i=0;i<count;i++) {
            VkPhysicalDeviceProperties p;
            vkGetPhysicalDeviceProperties(devices[i],&p);
            uint32_t n=0, compute=0;
            vkGetPhysicalDeviceQueueFamilyProperties(devices[i],&n,NULL);
            VkQueueFamilyProperties *q=n ? calloc(n,sizeof *q) : NULL;
            if(q) {
                vkGetPhysicalDeviceQueueFamilyProperties(devices[i],&n,q);
                for(uint32_t j=0;j<n;j++) if(q[j].queueFlags & VK_QUEUE_COMPUTE_BIT) compute++;
            }
            line(r,"  %s, Vulkan %u.%u.%u, device type %u, vendor 0x%x\n",
                 p.deviceName,VK_VERSION_MAJOR(p.apiVersion),VK_VERSION_MINOR(p.apiVersion),
                 VK_VERSION_PATCH(p.apiVersion),(unsigned)p.deviceType,p.vendorID);
            if(q || !n) line(r,"    Compute queue families: %u; max workgroup invocations: %u\n",
                             compute,p.limits.maxComputeWorkGroupInvocations);
            else line(r,"    Queue allocation failed\n");
            free(q);
        }
        if(rc==VK_INCOMPLETE) line(r,"  Device enumeration incomplete\n");
    } else {
        line(r,"  Device enumeration failed: %d\n",(int)rc);
    }
    free(devices);
    vkDestroyInstance(inst,NULL);
}
