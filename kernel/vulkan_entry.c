/* Experimental global Vulkan ABI, not a complete ICD.
 * No usable physical device exists yet. Never advertise one. */
#define VK_NO_PROTOTYPES
#include <vulkan/vulkan.h>
#include <string.h>
#include <stdlib.h>

/* Host-side experimental instance object; not loader ICD dispatchable. */
struct VkInstance_T { VkAllocationCallbacks allocator; int custom; };

VKAPI_ATTR VkResult VKAPI_CALL vkEnumerateInstanceVersion(uint32_t *version)
{
    if (!version) return VK_ERROR_INITIALIZATION_FAILED;
    *version = VK_API_VERSION_1_0;
    return VK_SUCCESS;
}

VKAPI_ATTR VkResult VKAPI_CALL vkEnumerateInstanceExtensionProperties(
    const char *layer, uint32_t *count, VkExtensionProperties *properties)
{
    (void)properties;
    if (!count) return VK_ERROR_INITIALIZATION_FAILED;
    if (layer) return VK_ERROR_LAYER_NOT_PRESENT;
    *count = 0;
    return VK_SUCCESS;
}

VKAPI_ATTR VkResult VKAPI_CALL vkEnumerateInstanceLayerProperties(
    uint32_t *count, VkLayerProperties *properties)
{
    (void)properties;
    if (!count) return VK_ERROR_INITIALIZATION_FAILED;
    *count = 0;
    return VK_SUCCESS;
}

VKAPI_ATTR VkResult VKAPI_CALL vkCreateInstance(
    const VkInstanceCreateInfo *info, const VkAllocationCallbacks *allocator,
    VkInstance *instance)
{
    if (!instance) return VK_ERROR_INITIALIZATION_FAILED;
    *instance = VK_NULL_HANDLE;
    if (!info || info->sType != VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO)
        return VK_ERROR_INITIALIZATION_FAILED;
    if (info->enabledLayerCount) return VK_ERROR_LAYER_NOT_PRESENT;
    if (info->enabledExtensionCount) return VK_ERROR_EXTENSION_NOT_PRESENT;
    if (info->pApplicationInfo && info->pApplicationInfo->sType != VK_STRUCTURE_TYPE_APPLICATION_INFO)
        return VK_ERROR_INITIALIZATION_FAILED;
    if (info->pApplicationInfo && info->pApplicationInfo->apiVersion > VK_API_VERSION_1_0)
        return VK_ERROR_INCOMPATIBLE_DRIVER;
    if (allocator && (!allocator->pfnAllocation || !allocator->pfnFree || !allocator->pfnReallocation))
        return VK_ERROR_INITIALIZATION_FAILED;
    struct VkInstance_T *obj = allocator ?
        allocator->pfnAllocation(allocator->pUserData, sizeof(*obj), _Alignof(struct VkInstance_T), VK_SYSTEM_ALLOCATION_SCOPE_INSTANCE) :
        malloc(sizeof(*obj));
    if (!obj) return VK_ERROR_OUT_OF_HOST_MEMORY;
    obj->custom = allocator != NULL;
    if (allocator) obj->allocator = *allocator;
    *instance = obj;
    return VK_SUCCESS;
}

VKAPI_ATTR void VKAPI_CALL vkDestroyInstance(VkInstance instance, const VkAllocationCallbacks *allocator)
{
    (void)allocator;
    if (!instance) return;
    if (instance->custom) {
        VkAllocationCallbacks a = instance->allocator;
        a.pfnFree(a.pUserData, instance);
    } else free(instance);
}

VKAPI_ATTR VkResult VKAPI_CALL vkEnumeratePhysicalDevices(
    VkInstance instance, uint32_t *count, VkPhysicalDevice *devices)
{
    (void)devices;
    if (!instance || !count) return VK_ERROR_INITIALIZATION_FAILED;
    *count = 0; /* No Vulkan-capable backend registered. */
    return VK_SUCCESS;
}

VKAPI_ATTR VkResult VKAPI_CALL vkCreateDevice(
    VkPhysicalDevice physical, const VkDeviceCreateInfo *info,
    const VkAllocationCallbacks *allocator, VkDevice *device)
{
    (void)physical; (void)info; (void)allocator;
    if (device) *device = VK_NULL_HANDLE;
    return VK_ERROR_INITIALIZATION_FAILED;
}

VKAPI_ATTR PFN_vkVoidFunction VKAPI_CALL vkGetDeviceProcAddr(VkDevice device, const char *name)
{
    (void)device; (void)name;
    return 0;
}

VKAPI_ATTR PFN_vkVoidFunction VKAPI_CALL vkGetInstanceProcAddr(
    VkInstance instance, const char *name)
{
    if (!name) return 0;
#define ENTRY(fn) if (!strcmp(name, #fn)) return (PFN_vkVoidFunction)fn
    ENTRY(vkGetInstanceProcAddr);
    ENTRY(vkEnumerateInstanceVersion);
    ENTRY(vkEnumerateInstanceExtensionProperties);
    ENTRY(vkEnumerateInstanceLayerProperties);
    ENTRY(vkCreateInstance);
    if (instance) {
        ENTRY(vkDestroyInstance);
        ENTRY(vkEnumeratePhysicalDevices);
        ENTRY(vkCreateDevice);
        ENTRY(vkGetDeviceProcAddr);
    }
#undef ENTRY
    return 0;
}
