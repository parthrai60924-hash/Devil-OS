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
    assert(vkCreateInstance(&info,0,&instance)==VK_ERROR_INCOMPATIBLE_DRIVER);
    assert(instance==VK_NULL_HANDLE);
    return 0;
}
