#include <vulkan/vulkan.h>
#include <assert.h>
int main(void)
{
    uint32_t n=99;
    assert(vkGetInstanceProcAddr(VK_NULL_HANDLE,"vkCreateInstance"));
    assert(vkGetInstanceProcAddr(VK_NULL_HANDLE,"vkGetInstanceProcAddr"));
    assert(!vkGetInstanceProcAddr(VK_NULL_HANDLE,"vkCmdDraw"));
    assert(!vkGetInstanceProcAddr(VK_NULL_HANDLE,"unknown"));
    assert(vkEnumerateInstanceVersion(&n)==VK_SUCCESS);
    assert(n==VK_API_VERSION_1_0);
    assert(vkEnumerateInstanceExtensionProperties(0,&n,0)==VK_SUCCESS && n==0);
    assert(vkEnumerateInstanceLayerProperties(&n,0)==VK_SUCCESS && n==0);
    VkInstanceCreateInfo info={.sType=VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
    VkInstance instance=VK_NULL_HANDLE;
    assert(vkCreateInstance(&info,0,&instance)==VK_SUCCESS);
    assert(instance!=VK_NULL_HANDLE);
    assert(vkGetInstanceProcAddr(instance,"vkDestroyInstance"));
    assert(vkGetInstanceProcAddr(instance,"vkEnumeratePhysicalDevices"));
    assert(!vkGetInstanceProcAddr(VK_NULL_HANDLE,"vkDestroyInstance"));
    n=99;
    assert(vkEnumeratePhysicalDevices(instance,&n,0)==VK_SUCCESS && n==0);
    vkDestroyInstance(instance,0);
    vkDestroyInstance(VK_NULL_HANDLE,0);
    info.enabledExtensionCount=1;
    assert(vkCreateInstance(&info,0,&instance)==VK_ERROR_EXTENSION_NOT_PRESENT);
    assert(instance==VK_NULL_HANDLE);
    return 0;
}
