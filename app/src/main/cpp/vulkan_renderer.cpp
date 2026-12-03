#include "ps1_engine.h"
#ifndef VK_USE_PLATFORM_ANDROID_KHR
#define VK_USE_PLATFORM_ANDROID_KHR
#endif
#define VK_NO_PROTOTYPES
#include <vulkan/vulkan.h>
#include <dlfcn.h>
#include <cstring>
#include <vector>
#include <mutex>
#include <algorithm>
#include <android/log.h>

#define VK_LOGI(...) __android_log_print(ANDROID_LOG_INFO, "JoJoVulkan", __VA_ARGS__)
#define VK_LOGE(...) __android_log_print(ANDROID_LOG_ERROR, "JoJoVulkan", __VA_ARGS__)

static const uint32_t VERT_SPV[] = {
    0x07230203u, 0x00010000u, 0x00000000u, 0x0000002Cu, 0x00000000u, 0x00020011u, 0x00000001u, 0x0003000Eu,
    0x00000000u, 0x00000001u, 0x0008000Fu, 0x00000000u, 0x00000018u, 0x6E69616Du, 0x00000000u, 0x0000000Du,
    0x0000000Eu, 0x0000000Fu, 0x00040047u, 0x0000000Du, 0x0000000Bu, 0x00000000u, 0x00040047u, 0x0000000Eu,
    0x0000000Bu, 0x0000002Au, 0x00040047u, 0x0000000Fu, 0x0000001Eu, 0x00000000u, 0x00030047u, 0x00000007u,
    0x00000002u, 0x00050048u, 0x00000007u, 0x00000000u, 0x00000023u, 0x00000000u, 0x00050048u, 0x00000007u,
    0x00000001u, 0x00000023u, 0x00000004u, 0x00050048u, 0x00000007u, 0x00000002u, 0x00000023u, 0x00000008u,
    0x00050048u, 0x00000007u, 0x00000003u, 0x00000023u, 0x0000000Cu, 0x00020013u, 0x00000001u, 0x00030021u,
    0x00000002u, 0x00000001u, 0x00030016u, 0x00000003u, 0x00000020u, 0x00040015u, 0x00000004u, 0x00000020u,
    0x00000001u, 0x00040017u, 0x00000005u, 0x00000003u, 0x00000002u, 0x00040017u, 0x00000006u, 0x00000003u,
    0x00000004u, 0x0006001Eu, 0x00000007u, 0x00000003u, 0x00000003u, 0x00000003u, 0x00000003u, 0x00040020u,
    0x00000008u, 0x00000003u, 0x00000006u, 0x00040020u, 0x00000009u, 0x00000001u, 0x00000004u, 0x00040020u,
    0x0000000Au, 0x00000003u, 0x00000005u, 0x00040020u, 0x0000000Bu, 0x00000009u, 0x00000007u, 0x00040020u,
    0x0000000Cu, 0x00000009u, 0x00000003u, 0x0004002Bu, 0x00000004u, 0x00000011u, 0x00000000u, 0x0004002Bu,
    0x00000004u, 0x00000012u, 0x00000001u, 0x0004002Bu, 0x00000004u, 0x00000013u, 0x00000002u, 0x0004002Bu,
    0x00000003u, 0x00000014u, 0xBF800000u, 0x0004002Bu, 0x00000003u, 0x00000015u, 0x00000000u, 0x0004002Bu,
    0x00000003u, 0x00000016u, 0x3F800000u, 0x0004002Bu, 0x00000003u, 0x00000017u, 0x40000000u, 0x0004003Bu,
    0x00000008u, 0x0000000Du, 0x00000003u, 0x0004003Bu, 0x00000009u, 0x0000000Eu, 0x00000001u, 0x0004003Bu,
    0x0000000Au, 0x0000000Fu, 0x00000003u, 0x0004003Bu, 0x0000000Bu, 0x00000010u, 0x00000009u, 0x00050036u,
    0x00000001u, 0x00000018u, 0x00000000u, 0x00000002u, 0x000200F8u, 0x00000019u, 0x0004003Du, 0x00000004u,
    0x0000001Au, 0x0000000Eu, 0x000500AAu, 0x00000004u, 0x0000001Bu, 0x0000001Au, 0x00000012u, 0x000500C4u,
    0x00000004u, 0x0000001Cu, 0x0000001Bu, 0x00000012u, 0x000500AAu, 0x00000004u, 0x0000001Du, 0x0000001Au,
    0x00000013u, 0x0004006Fu, 0x00000003u, 0x0000001Eu, 0x0000001Cu, 0x0004006Fu, 0x00000003u, 0x0000001Fu,
    0x0000001Du, 0x00050041u, 0x0000000Cu, 0x00000020u, 0x00000010u, 0x00000011u, 0x00050041u, 0x0000000Cu,
    0x00000021u, 0x00000010u, 0x00000012u, 0x0004003Du, 0x00000003u, 0x00000022u, 0x00000020u, 0x0004003Du,
    0x00000003u, 0x00000023u, 0x00000021u, 0x00050085u, 0x00000003u, 0x00000024u, 0x0000001Eu, 0x00000022u,
    0x00050085u, 0x00000003u, 0x00000025u, 0x0000001Fu, 0x00000023u, 0x00050050u, 0x00000005u, 0x00000026u,
    0x00000024u, 0x00000025u, 0x0003003Eu, 0x0000000Fu, 0x00000026u, 0x00050085u, 0x00000003u, 0x00000027u,
    0x0000001Eu, 0x00000017u, 0x00050081u, 0x00000003u, 0x00000028u, 0x00000027u, 0x00000014u, 0x00050085u,
    0x00000003u, 0x00000029u, 0x0000001Fu, 0x00000017u, 0x00050081u, 0x00000003u, 0x0000002Au, 0x00000029u,
    0x00000014u, 0x00070050u, 0x00000006u, 0x0000002Bu, 0x00000028u, 0x0000002Au, 0x00000015u, 0x00000016u,
    0x0003003Eu, 0x0000000Du, 0x0000002Bu, 0x000100FDu, 0x00010038u,
};

static const uint32_t FRAG_SPV[] = {
    0x07230203u, 0x00010000u, 0x00000000u, 0x00000034u, 0x00000000u, 0x00020011u, 0x00000001u, 0x0003000Eu,
    0x00000000u, 0x00000001u, 0x0008000Fu, 0x00000004u, 0x0000001Du, 0x6E69616Du, 0x00000000u, 0x00000012u,
    0x00000013u, 0x00000014u, 0x00030010u, 0x0000001Du, 0x00000007u, 0x00040047u, 0x00000012u, 0x0000001Eu,
    0x00000000u, 0x00040047u, 0x00000013u, 0x0000001Eu, 0x00000000u, 0x00040047u, 0x00000014u, 0x0000000Bu,
    0x0000000Fu, 0x00040047u, 0x00000015u, 0x00000022u, 0x00000000u, 0x00040047u, 0x00000015u, 0x00000021u,
    0x00000000u, 0x00030047u, 0x0000000Bu, 0x00000002u, 0x00050048u, 0x0000000Bu, 0x00000000u, 0x00000023u,
    0x00000000u, 0x00050048u, 0x0000000Bu, 0x00000001u, 0x00000023u, 0x00000004u, 0x00050048u, 0x0000000Bu,
    0x00000002u, 0x00000023u, 0x00000008u, 0x00050048u, 0x0000000Bu, 0x00000003u, 0x00000023u, 0x0000000Cu,
    0x00020013u, 0x00000001u, 0x00030021u, 0x00000002u, 0x00000001u, 0x00030016u, 0x00000003u, 0x00000020u,
    0x00040015u, 0x00000004u, 0x00000020u, 0x00000001u, 0x00020014u, 0x00000005u, 0x00040017u, 0x00000006u,
    0x00000003u, 0x00000002u, 0x00040017u, 0x00000007u, 0x00000003u, 0x00000003u, 0x00040017u, 0x00000008u,
    0x00000003u, 0x00000004u, 0x00090019u, 0x00000009u, 0x00000003u, 0x00000001u, 0x00000000u, 0x00000000u,
    0x00000000u, 0x00000001u, 0x00000000u, 0x0003001Bu, 0x0000000Au, 0x00000009u, 0x0006001Eu, 0x0000000Bu,
    0x00000003u, 0x00000003u, 0x00000003u, 0x00000003u, 0x00040020u, 0x0000000Cu, 0x00000001u, 0x00000006u,
    0x00040020u, 0x0000000Du, 0x00000003u, 0x00000008u, 0x00040020u, 0x0000000Eu, 0x00000001u, 0x00000008u,
    0x00040020u, 0x0000000Fu, 0x00000000u, 0x0000000Au, 0x00040020u, 0x00000010u, 0x00000009u, 0x0000000Bu,
    0x00040020u, 0x00000011u, 0x00000009u, 0x00000003u, 0x0004002Bu, 0x00000004u, 0x00000017u, 0x00000002u,
    0x0004002Bu, 0x00000003u, 0x00000018u, 0x3F000000u, 0x0004002Bu, 0x00000003u, 0x00000019u, 0x3F3851ECu,
    0x0004002Bu, 0x00000003u, 0x0000001Au, 0x3F800000u, 0x0004002Bu, 0x00000003u, 0x0000001Bu, 0x40000000u,
    0x0004002Bu, 0x00000003u, 0x0000001Cu, 0x40800000u, 0x0004003Bu, 0x0000000Cu, 0x00000012u, 0x00000001u,
    0x0004003Bu, 0x0000000Du, 0x00000013u, 0x00000003u, 0x0004003Bu, 0x0000000Eu, 0x00000014u, 0x00000001u,
    0x0004003Bu, 0x0000000Fu, 0x00000015u, 0x00000000u, 0x0004003Bu, 0x00000010u, 0x00000016u, 0x00000009u,
    0x00050036u, 0x00000001u, 0x0000001Du, 0x00000000u, 0x00000002u, 0x000200F8u, 0x0000001Eu, 0x0004003Du,
    0x00000006u, 0x0000001Fu, 0x00000012u, 0x0004003Du, 0x0000000Au, 0x00000020u, 0x00000015u, 0x00050057u,
    0x00000008u, 0x00000021u, 0x00000020u, 0x0000001Fu, 0x00050051u, 0x00000003u, 0x00000022u, 0x00000021u,
    0x00000000u, 0x00050051u, 0x00000003u, 0x00000023u, 0x00000021u, 0x00000001u, 0x00050051u, 0x00000003u,
    0x00000024u, 0x00000021u, 0x00000002u, 0x00060050u, 0x00000007u, 0x00000025u, 0x00000022u, 0x00000023u,
    0x00000024u, 0x00050041u, 0x00000011u, 0x00000026u, 0x00000016u, 0x00000017u, 0x0004003Du, 0x00000003u,
    0x00000027u, 0x00000026u, 0x000500BAu, 0x00000005u, 0x00000028u, 0x00000027u, 0x00000018u, 0x0004003Du,
    0x00000008u, 0x00000029u, 0x00000014u, 0x00050051u, 0x00000003u, 0x0000002Au, 0x00000029u, 0x00000001u,
    0x0005008Cu, 0x00000003u, 0x0000002Bu, 0x0000002Au, 0x0000001Cu, 0x000500BEu, 0x00000005u, 0x0000002Cu,
    0x0000002Bu, 0x0000001Bu, 0x000500A7u, 0x00000005u, 0x0000002Du, 0x00000028u, 0x0000002Cu, 0x000600A9u,
    0x00000003u, 0x0000002Eu, 0x0000002Du, 0x00000019u, 0x0000001Au, 0x0005008Eu, 0x00000007u, 0x0000002Fu,
    0x00000025u, 0x0000002Eu, 0x00050051u, 0x00000003u, 0x00000030u, 0x0000002Fu, 0x00000000u, 0x00050051u,
    0x00000003u, 0x00000031u, 0x0000002Fu, 0x00000001u, 0x00050051u, 0x00000003u, 0x00000032u, 0x0000002Fu,
    0x00000002u, 0x00070050u, 0x00000008u, 0x00000033u, 0x00000030u, 0x00000031u, 0x00000032u, 0x0000001Au,
    0x0003003Eu, 0x00000013u, 0x00000033u, 0x000100FDu, 0x00010038u,
};

struct PushConstants {
    float uScale;
    float vScale;
    float scanline;
    float pad;
};

static constexpr uint32_t MAX_TEX_W = 1024;
static constexpr uint32_t MAX_TEX_H = 512;
static constexpr VkDeviceSize STAGING_SIZE = MAX_TEX_W * MAX_TEX_H * 4;

// Dynamic Vulkan Function Pointers
static void* g_vkLib = nullptr;
static PFN_vkGetInstanceProcAddr p_vkGetInstanceProcAddr = nullptr;
static PFN_vkCreateInstance p_vkCreateInstance = nullptr;
static PFN_vkDestroyInstance p_vkDestroyInstance = nullptr;
static PFN_vkEnumeratePhysicalDevices p_vkEnumeratePhysicalDevices = nullptr;
static PFN_vkGetPhysicalDeviceQueueFamilyProperties p_vkGetPhysicalDeviceQueueFamilyProperties = nullptr;
static PFN_vkGetPhysicalDeviceMemoryProperties p_vkGetPhysicalDeviceMemoryProperties = nullptr;
static PFN_vkCreateDevice p_vkCreateDevice = nullptr;
static PFN_vkGetDeviceProcAddr p_vkGetDeviceProcAddr = nullptr;
static PFN_vkCreateAndroidSurfaceKHR p_vkCreateAndroidSurfaceKHR = nullptr;
static PFN_vkDestroySurfaceKHR p_vkDestroySurfaceKHR = nullptr;
static PFN_vkGetPhysicalDeviceSurfaceSupportKHR p_vkGetPhysicalDeviceSurfaceSupportKHR = nullptr;
static PFN_vkGetPhysicalDeviceSurfaceCapabilitiesKHR p_vkGetPhysicalDeviceSurfaceCapabilitiesKHR = nullptr;
static PFN_vkGetPhysicalDeviceSurfaceFormatsKHR p_vkGetPhysicalDeviceSurfaceFormatsKHR = nullptr;
static PFN_vkGetPhysicalDeviceSurfacePresentModesKHR p_vkGetPhysicalDeviceSurfacePresentModesKHR = nullptr;

static PFN_vkDestroyDevice p_vkDestroyDevice = nullptr;
static PFN_vkGetDeviceQueue p_vkGetDeviceQueue = nullptr;
static PFN_vkDeviceWaitIdle p_vkDeviceWaitIdle = nullptr;
static PFN_vkCreateSwapchainKHR p_vkCreateSwapchainKHR = nullptr;
static PFN_vkDestroySwapchainKHR p_vkDestroySwapchainKHR = nullptr;
static PFN_vkGetSwapchainImagesKHR p_vkGetSwapchainImagesKHR = nullptr;
static PFN_vkAcquireNextImageKHR p_vkAcquireNextImageKHR = nullptr;
static PFN_vkQueuePresentKHR p_vkQueuePresentKHR = nullptr;
static PFN_vkCreateImageView p_vkCreateImageView = nullptr;
static PFN_vkDestroyImageView p_vkDestroyImageView = nullptr;
static PFN_vkCreateRenderPass p_vkCreateRenderPass = nullptr;
static PFN_vkDestroyRenderPass p_vkDestroyRenderPass = nullptr;
static PFN_vkCreateFramebuffer p_vkCreateFramebuffer = nullptr;
static PFN_vkDestroyFramebuffer p_vkDestroyFramebuffer = nullptr;
static PFN_vkCreateShaderModule p_vkCreateShaderModule = nullptr;
static PFN_vkDestroyShaderModule p_vkDestroyShaderModule = nullptr;
static PFN_vkCreateDescriptorSetLayout p_vkCreateDescriptorSetLayout = nullptr;
static PFN_vkDestroyDescriptorSetLayout p_vkDestroyDescriptorSetLayout = nullptr;
static PFN_vkCreatePipelineLayout p_vkCreatePipelineLayout = nullptr;
static PFN_vkDestroyPipelineLayout p_vkDestroyPipelineLayout = nullptr;
static PFN_vkCreateGraphicsPipelines p_vkCreateGraphicsPipelines = nullptr;
static PFN_vkDestroyPipeline p_vkDestroyPipeline = nullptr;
static PFN_vkCreateBuffer p_vkCreateBuffer = nullptr;
static PFN_vkDestroyBuffer p_vkDestroyBuffer = nullptr;
static PFN_vkGetBufferMemoryRequirements p_vkGetBufferMemoryRequirements = nullptr;
static PFN_vkAllocateMemory p_vkAllocateMemory = nullptr;
static PFN_vkFreeMemory p_vkFreeMemory = nullptr;
static PFN_vkBindBufferMemory p_vkBindBufferMemory = nullptr;
static PFN_vkMapMemory p_vkMapMemory = nullptr;
static PFN_vkUnmapMemory p_vkUnmapMemory = nullptr;
static PFN_vkCreateImage p_vkCreateImage = nullptr;
static PFN_vkDestroyImage p_vkDestroyImage = nullptr;
static PFN_vkGetImageMemoryRequirements p_vkGetImageMemoryRequirements = nullptr;
static PFN_vkBindImageMemory p_vkBindImageMemory = nullptr;
static PFN_vkCreateSampler p_vkCreateSampler = nullptr;
static PFN_vkDestroySampler p_vkDestroySampler = nullptr;
static PFN_vkCreateDescriptorPool p_vkCreateDescriptorPool = nullptr;
static PFN_vkDestroyDescriptorPool p_vkDestroyDescriptorPool = nullptr;
static PFN_vkAllocateDescriptorSets p_vkAllocateDescriptorSets = nullptr;
static PFN_vkUpdateDescriptorSets p_vkUpdateDescriptorSets = nullptr;
static PFN_vkCreateCommandPool p_vkCreateCommandPool = nullptr;
static PFN_vkDestroyCommandPool p_vkDestroyCommandPool = nullptr;
static PFN_vkAllocateCommandBuffers p_vkAllocateCommandBuffers = nullptr;
static PFN_vkBeginCommandBuffer p_vkBeginCommandBuffer = nullptr;
static PFN_vkEndCommandBuffer p_vkEndCommandBuffer = nullptr;
static PFN_vkResetCommandBuffer p_vkResetCommandBuffer = nullptr;
static PFN_vkCmdPipelineBarrier p_vkCmdPipelineBarrier = nullptr;
static PFN_vkCmdCopyBufferToImage p_vkCmdCopyBufferToImage = nullptr;
static PFN_vkCmdBeginRenderPass p_vkCmdBeginRenderPass = nullptr;
static PFN_vkCmdEndRenderPass p_vkCmdEndRenderPass = nullptr;
static PFN_vkCmdBindPipeline p_vkCmdBindPipeline = nullptr;
static PFN_vkCmdBindDescriptorSets p_vkCmdBindDescriptorSets = nullptr;
static PFN_vkCmdSetViewport p_vkCmdSetViewport = nullptr;
static PFN_vkCmdSetScissor p_vkCmdSetScissor = nullptr;
static PFN_vkCmdPushConstants p_vkCmdPushConstants = nullptr;
static PFN_vkCmdDraw p_vkCmdDraw = nullptr;
static PFN_vkCreateSemaphore p_vkCreateSemaphore = nullptr;
static PFN_vkDestroySemaphore p_vkDestroySemaphore = nullptr;
static PFN_vkCreateFence p_vkCreateFence = nullptr;
static PFN_vkDestroyFence p_vkDestroyFence = nullptr;
static PFN_vkWaitForFences p_vkWaitForFences = nullptr;
static PFN_vkResetFences p_vkResetFences = nullptr;
static PFN_vkQueueSubmit p_vkQueueSubmit = nullptr;

// Vulkan State
static std::mutex g_vkMutex;
static bool g_vkReady = false;
static bool g_needSwapchainRecreate = false;
static int g_reqWidth = 1280;
static int g_reqHeight = 720;

static VkInstance g_instance = VK_NULL_HANDLE;
static VkPhysicalDevice g_physDevice = VK_NULL_HANDLE;
static VkDevice g_device = VK_NULL_HANDLE;
static uint32_t g_queueFamily = 0;
static VkQueue g_queue = VK_NULL_HANDLE;
static VkSurfaceKHR g_surface = VK_NULL_HANDLE;

static VkFormat g_swapFormat = VK_FORMAT_R8G8B8A8_UNORM;
static VkExtent2D g_swapExtent = {1280, 720};
static VkSwapchainKHR g_swapchain = VK_NULL_HANDLE;
static std::vector<VkImage> g_swapImages;
static std::vector<VkImageView> g_swapViews;
static std::vector<VkFramebuffer> g_framebuffers;

static VkRenderPass g_renderPass = VK_NULL_HANDLE;
static VkDescriptorSetLayout g_descSetLayout = VK_NULL_HANDLE;
static VkPipelineLayout g_pipelineLayout = VK_NULL_HANDLE;
static VkPipeline g_pipeline = VK_NULL_HANDLE;

static VkBuffer g_stagingBuf = VK_NULL_HANDLE;
static VkDeviceMemory g_stagingMem = VK_NULL_HANDLE;
static void* g_stagingMapped = nullptr;

static VkImage g_texImage = VK_NULL_HANDLE;
static VkDeviceMemory g_texMem = VK_NULL_HANDLE;
static VkImageView g_texView = VK_NULL_HANDLE;
static VkSampler g_samplerNearest = VK_NULL_HANDLE;
static VkSampler g_samplerLinear = VK_NULL_HANDLE;
static VkDescriptorPool g_descPool = VK_NULL_HANDLE;
static VkDescriptorSet g_descSetNearest = VK_NULL_HANDLE;
static VkDescriptorSet g_descSetLinear = VK_NULL_HANDLE;

static VkCommandPool g_cmdPool = VK_NULL_HANDLE;
static VkCommandBuffer g_cmdBuf = VK_NULL_HANDLE;
static VkSemaphore g_semImgAvail = VK_NULL_HANDLE;
static VkSemaphore g_semRenderDone = VK_NULL_HANDLE;
static VkFence g_fenceInFlight = VK_NULL_HANDLE;

#define LOAD_INST_FN(name) p_##name = reinterpret_cast<PFN_##name>(p_vkGetInstanceProcAddr(g_instance, #name))
#define LOAD_DEV_FN(name) p_##name = reinterpret_cast<PFN_##name>(p_vkGetDeviceProcAddr(g_device, #name))

static bool loadVulkanLoader() {
    if (!g_vkLib) {
        g_vkLib = dlopen("libvulkan.so", RTLD_NOW | RTLD_LOCAL);
        if (!g_vkLib) return false;
    }
    p_vkGetInstanceProcAddr = reinterpret_cast<PFN_vkGetInstanceProcAddr>(dlsym(g_vkLib, "vkGetInstanceProcAddr"));
    if (!p_vkGetInstanceProcAddr) return false;
    p_vkCreateInstance = reinterpret_cast<PFN_vkCreateInstance>(p_vkGetInstanceProcAddr(VK_NULL_HANDLE, "vkCreateInstance"));
    return p_vkCreateInstance != nullptr;
}

static uint32_t findMemoryType(uint32_t typeBits, VkMemoryPropertyFlags props) {
    VkPhysicalDeviceMemoryProperties memProps{};
    p_vkGetPhysicalDeviceMemoryProperties(g_physDevice, &memProps);
    for (uint32_t i = 0; i < memProps.memoryTypeCount; ++i) {
        if ((typeBits & (1u << i)) && (memProps.memoryTypes[i].propertyFlags & props) == props) {
            return i;
        }
    }
    return UINT32_MAX;
}

static void destroySwapchainObjects() {
    for (auto fb : g_framebuffers) {
        if (fb != VK_NULL_HANDLE) p_vkDestroyFramebuffer(g_device, fb, nullptr);
    }
    g_framebuffers.clear();
    for (auto iv : g_swapViews) {
        if (iv != VK_NULL_HANDLE) p_vkDestroyImageView(g_device, iv, nullptr);
    }
    g_swapViews.clear();
    g_swapImages.clear();
    if (g_swapchain != VK_NULL_HANDLE) {
        p_vkDestroySwapchainKHR(g_device, g_swapchain, nullptr);
        g_swapchain = VK_NULL_HANDLE;
    }
}

static bool createSwapchainObjects() {
    VkSurfaceCapabilitiesKHR caps{};
    if (p_vkGetPhysicalDeviceSurfaceCapabilitiesKHR(g_physDevice, g_surface, &caps) != VK_SUCCESS) return false;

    uint32_t fmtCount = 0;
    p_vkGetPhysicalDeviceSurfaceFormatsKHR(g_physDevice, g_surface, &fmtCount, nullptr);
    if (fmtCount == 0) return false;
    std::vector<VkSurfaceFormatKHR> formats(fmtCount);
    p_vkGetPhysicalDeviceSurfaceFormatsKHR(g_physDevice, g_surface, &fmtCount, formats.data());

    VkSurfaceFormatKHR chosenFmt = formats[0];
    for (const auto& f : formats) {
        if (f.format == VK_FORMAT_R8G8B8A8_UNORM || f.format == VK_FORMAT_B8G8R8A8_UNORM) {
            chosenFmt = f;
            break;
        }
    }
    g_swapFormat = chosenFmt.format;

    if (caps.currentExtent.width != UINT32_MAX && caps.currentExtent.width > 0 && caps.currentExtent.height > 0) {
        g_swapExtent = caps.currentExtent;
    } else {
        uint32_t w = static_cast<uint32_t>(std::max(1, g_reqWidth));
        uint32_t h = static_cast<uint32_t>(std::max(1, g_reqHeight));
        g_swapExtent.width = std::clamp(w, caps.minImageExtent.width, caps.maxImageExtent.width);
        g_swapExtent.height = std::clamp(h, caps.minImageExtent.height, caps.maxImageExtent.height);
    }

    uint32_t imgCount = caps.minImageCount + 1;
    if (caps.maxImageCount > 0 && imgCount > caps.maxImageCount) {
        imgCount = caps.maxImageCount;
    }

    VkCompositeAlphaFlagBitsKHR compAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
    if (!(caps.supportedCompositeAlpha & VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR)) {
        compAlpha = VK_COMPOSITE_ALPHA_INHERIT_BIT_KHR;
    }

    VkSwapchainCreateInfoKHR scInfo{};
    scInfo.sType = VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR;
    scInfo.surface = g_surface;
    scInfo.minImageCount = imgCount;
    scInfo.imageFormat = chosenFmt.format;
    scInfo.imageColorSpace = chosenFmt.colorSpace;
    scInfo.imageExtent = g_swapExtent;
    scInfo.imageArrayLayers = 1;
    scInfo.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
    scInfo.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
    scInfo.preTransform = caps.currentTransform;
    scInfo.compositeAlpha = compAlpha;
    scInfo.presentMode = VK_PRESENT_MODE_FIFO_KHR;
    scInfo.clipped = VK_TRUE;

    if (p_vkCreateSwapchainKHR(g_device, &scInfo, nullptr, &g_swapchain) != VK_SUCCESS) return false;

    uint32_t scImgCount = 0;
    p_vkGetSwapchainImagesKHR(g_device, g_swapchain, &scImgCount, nullptr);
    g_swapImages.resize(scImgCount);
    p_vkGetSwapchainImagesKHR(g_device, g_swapchain, &scImgCount, g_swapImages.data());

    if (g_renderPass == VK_NULL_HANDLE) {
        VkAttachmentDescription colorAtt{};
        colorAtt.format = g_swapFormat;
        colorAtt.samples = VK_SAMPLE_COUNT_1_BIT;
        colorAtt.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
        colorAtt.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        colorAtt.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        colorAtt.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        colorAtt.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        colorAtt.finalLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;

        VkAttachmentReference colorRef{0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
        VkSubpassDescription subpass{};
        subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
        subpass.colorAttachmentCount = 1;
        subpass.pColorAttachments = &colorRef;

        VkRenderPassCreateInfo rpInfo{};
        rpInfo.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
        rpInfo.attachmentCount = 1;
        rpInfo.pAttachments = &colorAtt;
        rpInfo.subpassCount = 1;
        rpInfo.pSubpasses = &subpass;
        if (p_vkCreateRenderPass(g_device, &rpInfo, nullptr, &g_renderPass) != VK_SUCCESS) return false;
    }

    g_swapViews.resize(scImgCount, VK_NULL_HANDLE);
    g_framebuffers.resize(scImgCount, VK_NULL_HANDLE);
    for (uint32_t i = 0; i < scImgCount; ++i) {
        VkImageViewCreateInfo ivInfo{};
        ivInfo.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
        ivInfo.image = g_swapImages[i];
        ivInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
        ivInfo.format = g_swapFormat;
        ivInfo.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        ivInfo.subresourceRange.levelCount = 1;
        ivInfo.subresourceRange.layerCount = 1;
        if (p_vkCreateImageView(g_device, &ivInfo, nullptr, &g_swapViews[i]) != VK_SUCCESS) return false;

        VkFramebufferCreateInfo fbInfo{};
        fbInfo.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
        fbInfo.renderPass = g_renderPass;
        fbInfo.attachmentCount = 1;
        fbInfo.pAttachments = &g_swapViews[i];
        fbInfo.width = g_swapExtent.width;
        fbInfo.height = g_swapExtent.height;
        fbInfo.layers = 1;
        if (p_vkCreateFramebuffer(g_device, &fbInfo, nullptr, &g_framebuffers[i]) != VK_SUCCESS) return false;
    }
    return true;
}

static void vk_shutdown_locked() {
    g_vkReady = false;
    if (g_device != VK_NULL_HANDLE && p_vkDeviceWaitIdle) {
        p_vkDeviceWaitIdle(g_device);
    }
    if (g_device != VK_NULL_HANDLE) {
        if (g_fenceInFlight != VK_NULL_HANDLE) { p_vkDestroyFence(g_device, g_fenceInFlight, nullptr); g_fenceInFlight = VK_NULL_HANDLE; }
        if (g_semImgAvail != VK_NULL_HANDLE) { p_vkDestroySemaphore(g_device, g_semImgAvail, nullptr); g_semImgAvail = VK_NULL_HANDLE; }
        if (g_semRenderDone != VK_NULL_HANDLE) { p_vkDestroySemaphore(g_device, g_semRenderDone, nullptr); g_semRenderDone = VK_NULL_HANDLE; }
        if (g_cmdPool != VK_NULL_HANDLE) { p_vkDestroyCommandPool(g_device, g_cmdPool, nullptr); g_cmdPool = VK_NULL_HANDLE; g_cmdBuf = VK_NULL_HANDLE; }
        if (g_descPool != VK_NULL_HANDLE) { p_vkDestroyDescriptorPool(g_device, g_descPool, nullptr); g_descPool = VK_NULL_HANDLE; }
        if (g_samplerNearest != VK_NULL_HANDLE) { p_vkDestroySampler(g_device, g_samplerNearest, nullptr); g_samplerNearest = VK_NULL_HANDLE; }
        if (g_samplerLinear != VK_NULL_HANDLE) { p_vkDestroySampler(g_device, g_samplerLinear, nullptr); g_samplerLinear = VK_NULL_HANDLE; }
        if (g_texView != VK_NULL_HANDLE) { p_vkDestroyImageView(g_device, g_texView, nullptr); g_texView = VK_NULL_HANDLE; }
        if (g_texImage != VK_NULL_HANDLE) { p_vkDestroyImage(g_device, g_texImage, nullptr); g_texImage = VK_NULL_HANDLE; }
        if (g_texMem != VK_NULL_HANDLE) { p_vkFreeMemory(g_device, g_texMem, nullptr); g_texMem = VK_NULL_HANDLE; }
        if (g_stagingMapped && g_stagingMem != VK_NULL_HANDLE) { p_vkUnmapMemory(g_device, g_stagingMem); g_stagingMapped = nullptr; }
        if (g_stagingBuf != VK_NULL_HANDLE) { p_vkDestroyBuffer(g_device, g_stagingBuf, nullptr); g_stagingBuf = VK_NULL_HANDLE; }
        if (g_stagingMem != VK_NULL_HANDLE) { p_vkFreeMemory(g_device, g_stagingMem, nullptr); g_stagingMem = VK_NULL_HANDLE; }
        if (g_pipeline != VK_NULL_HANDLE) { p_vkDestroyPipeline(g_device, g_pipeline, nullptr); g_pipeline = VK_NULL_HANDLE; }
        if (g_pipelineLayout != VK_NULL_HANDLE) { p_vkDestroyPipelineLayout(g_device, g_pipelineLayout, nullptr); g_pipelineLayout = VK_NULL_HANDLE; }
        if (g_descSetLayout != VK_NULL_HANDLE) { p_vkDestroyDescriptorSetLayout(g_device, g_descSetLayout, nullptr); g_descSetLayout = VK_NULL_HANDLE; }
        destroySwapchainObjects();
        if (g_renderPass != VK_NULL_HANDLE) { p_vkDestroyRenderPass(g_device, g_renderPass, nullptr); g_renderPass = VK_NULL_HANDLE; }
        p_vkDestroyDevice(g_device, nullptr);
        g_device = VK_NULL_HANDLE;
    }
    if (g_instance != VK_NULL_HANDLE) {
        if (g_surface != VK_NULL_HANDLE) { p_vkDestroySurfaceKHR(g_instance, g_surface, nullptr); g_surface = VK_NULL_HANDLE; }
        p_vkDestroyInstance(g_instance, nullptr);
        g_instance = VK_NULL_HANDLE;
    }
    g_physDevice = VK_NULL_HANDLE;
}

bool vk_init(ANativeWindow* window) {
    std::lock_guard<std::mutex> lock(g_vkMutex);
    vk_shutdown_locked();
    if (!window || !loadVulkanLoader()) {
        VK_LOGE("Vulkan loader tidak tersedia pada perangkat ini.");
        return false;
    }

    g_reqWidth = std::max(1, ANativeWindow_getWidth(window));
    g_reqHeight = std::max(1, ANativeWindow_getHeight(window));

    VkApplicationInfo appInfo{};
    appInfo.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
    appInfo.pApplicationName = "JoJoPS1";
    appInfo.applicationVersion = VK_MAKE_VERSION(1, 0, 0);
    appInfo.pEngineName = "JoJoPS1Engine";
    appInfo.engineVersion = VK_MAKE_VERSION(1, 0, 0);
    appInfo.apiVersion = VK_API_VERSION_1_0;

    const char* instExts[] = { VK_KHR_SURFACE_EXTENSION_NAME, VK_KHR_ANDROID_SURFACE_EXTENSION_NAME };
    VkInstanceCreateInfo instInfo{};
    instInfo.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
    instInfo.pApplicationInfo = &appInfo;
    instInfo.enabledExtensionCount = 2;
    instInfo.ppEnabledExtensionNames = instExts;

    if (p_vkCreateInstance(&instInfo, nullptr, &g_instance) != VK_SUCCESS) {
        VK_LOGE("vkCreateInstance gagal.");
        return false;
    }

    LOAD_INST_FN(vkDestroyInstance);
    LOAD_INST_FN(vkEnumeratePhysicalDevices);
    LOAD_INST_FN(vkGetPhysicalDeviceQueueFamilyProperties);
    LOAD_INST_FN(vkGetPhysicalDeviceMemoryProperties);
    LOAD_INST_FN(vkCreateDevice);
    LOAD_INST_FN(vkGetDeviceProcAddr);
    LOAD_INST_FN(vkCreateAndroidSurfaceKHR);
    LOAD_INST_FN(vkDestroySurfaceKHR);
    LOAD_INST_FN(vkGetPhysicalDeviceSurfaceSupportKHR);
    LOAD_INST_FN(vkGetPhysicalDeviceSurfaceCapabilitiesKHR);
    LOAD_INST_FN(vkGetPhysicalDeviceSurfaceFormatsKHR);
    LOAD_INST_FN(vkGetPhysicalDeviceSurfacePresentModesKHR);

    VkAndroidSurfaceCreateInfoKHR surfInfo{};
    surfInfo.sType = VK_STRUCTURE_TYPE_ANDROID_SURFACE_CREATE_INFO_KHR;
    surfInfo.window = window;
    if (p_vkCreateAndroidSurfaceKHR(g_instance, &surfInfo, nullptr, &g_surface) != VK_SUCCESS) {
        VK_LOGE("vkCreateAndroidSurfaceKHR gagal.");
        vk_shutdown_locked();
        return false;
    }

    uint32_t gpuCount = 0;
    p_vkEnumeratePhysicalDevices(g_instance, &gpuCount, nullptr);
    if (gpuCount == 0) {
        vk_shutdown_locked();
        return false;
    }
    std::vector<VkPhysicalDevice> gpus(gpuCount);
    p_vkEnumeratePhysicalDevices(g_instance, &gpuCount, gpus.data());

    for (auto gpu : gpus) {
        uint32_t qCount = 0;
        p_vkGetPhysicalDeviceQueueFamilyProperties(gpu, &qCount, nullptr);
        std::vector<VkQueueFamilyProperties> qProps(qCount);
        p_vkGetPhysicalDeviceQueueFamilyProperties(gpu, &qCount, qProps.data());
        for (uint32_t i = 0; i < qCount; ++i) {
            VkBool32 presentSupport = VK_FALSE;
            p_vkGetPhysicalDeviceSurfaceSupportKHR(gpu, i, g_surface, &presentSupport);
            if ((qProps[i].queueFlags & VK_QUEUE_GRAPHICS_BIT) && presentSupport == VK_TRUE) {
                g_physDevice = gpu;
                g_queueFamily = i;
                break;
            }
        }
        if (g_physDevice != VK_NULL_HANDLE) break;
    }

    if (g_physDevice == VK_NULL_HANDLE) {
        vk_shutdown_locked();
        return false;
    }

    float qPriority = 1.0f;
    VkDeviceQueueCreateInfo qInfo{};
    qInfo.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
    qInfo.queueFamilyIndex = g_queueFamily;
    qInfo.queueCount = 1;
    qInfo.pQueuePriorities = &qPriority;

    const char* devExts[] = { VK_KHR_SWAPCHAIN_EXTENSION_NAME };
    VkDeviceCreateInfo devInfo{};
    devInfo.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
    devInfo.queueCreateInfoCount = 1;
    devInfo.pQueueCreateInfos = &qInfo;
    devInfo.enabledExtensionCount = 1;
    devInfo.ppEnabledExtensionNames = devExts;

    if (p_vkCreateDevice(g_physDevice, &devInfo, nullptr, &g_device) != VK_SUCCESS) {
        vk_shutdown_locked();
        return false;
    }

    LOAD_DEV_FN(vkDestroyDevice);
    LOAD_DEV_FN(vkGetDeviceQueue);
    LOAD_DEV_FN(vkDeviceWaitIdle);
    LOAD_DEV_FN(vkCreateSwapchainKHR);
    LOAD_DEV_FN(vkDestroySwapchainKHR);
    LOAD_DEV_FN(vkGetSwapchainImagesKHR);
    LOAD_DEV_FN(vkAcquireNextImageKHR);
    LOAD_DEV_FN(vkQueuePresentKHR);
    LOAD_DEV_FN(vkCreateImageView);
    LOAD_DEV_FN(vkDestroyImageView);
    LOAD_DEV_FN(vkCreateRenderPass);
    LOAD_DEV_FN(vkDestroyRenderPass);
    LOAD_DEV_FN(vkCreateFramebuffer);
    LOAD_DEV_FN(vkDestroyFramebuffer);
    LOAD_DEV_FN(vkCreateShaderModule);
    LOAD_DEV_FN(vkDestroyShaderModule);
    LOAD_DEV_FN(vkCreateDescriptorSetLayout);
    LOAD_DEV_FN(vkDestroyDescriptorSetLayout);
    LOAD_DEV_FN(vkCreatePipelineLayout);
    LOAD_DEV_FN(vkDestroyPipelineLayout);
    LOAD_DEV_FN(vkCreateGraphicsPipelines);
    LOAD_DEV_FN(vkDestroyPipeline);
    LOAD_DEV_FN(vkCreateBuffer);
    LOAD_DEV_FN(vkDestroyBuffer);
    LOAD_DEV_FN(vkGetBufferMemoryRequirements);
    LOAD_DEV_FN(vkAllocateMemory);
    LOAD_DEV_FN(vkFreeMemory);
    LOAD_DEV_FN(vkBindBufferMemory);
    LOAD_DEV_FN(vkMapMemory);
    LOAD_DEV_FN(vkUnmapMemory);
    LOAD_DEV_FN(vkCreateImage);
    LOAD_DEV_FN(vkDestroyImage);
    LOAD_DEV_FN(vkGetImageMemoryRequirements);
    LOAD_DEV_FN(vkBindImageMemory);
    LOAD_DEV_FN(vkCreateSampler);
    LOAD_DEV_FN(vkDestroySampler);
    LOAD_DEV_FN(vkCreateDescriptorPool);
    LOAD_DEV_FN(vkDestroyDescriptorPool);
    LOAD_DEV_FN(vkAllocateDescriptorSets);
    LOAD_DEV_FN(vkUpdateDescriptorSets);
    LOAD_DEV_FN(vkCreateCommandPool);
    LOAD_DEV_FN(vkDestroyCommandPool);
    LOAD_DEV_FN(vkAllocateCommandBuffers);
    LOAD_DEV_FN(vkBeginCommandBuffer);
    LOAD_DEV_FN(vkEndCommandBuffer);
    LOAD_DEV_FN(vkResetCommandBuffer);
    LOAD_DEV_FN(vkCmdPipelineBarrier);
    LOAD_DEV_FN(vkCmdCopyBufferToImage);
    LOAD_DEV_FN(vkCmdBeginRenderPass);
    LOAD_DEV_FN(vkCmdEndRenderPass);
    LOAD_DEV_FN(vkCmdBindPipeline);
    LOAD_DEV_FN(vkCmdBindDescriptorSets);
    LOAD_DEV_FN(vkCmdSetViewport);
    LOAD_DEV_FN(vkCmdSetScissor);
    LOAD_DEV_FN(vkCmdPushConstants);
    LOAD_DEV_FN(vkCmdDraw);
    LOAD_DEV_FN(vkCreateSemaphore);
    LOAD_DEV_FN(vkDestroySemaphore);
    LOAD_DEV_FN(vkCreateFence);
    LOAD_DEV_FN(vkDestroyFence);
    LOAD_DEV_FN(vkWaitForFences);
    LOAD_DEV_FN(vkResetFences);
    LOAD_DEV_FN(vkQueueSubmit);

    p_vkGetDeviceQueue(g_device, g_queueFamily, 0, &g_queue);

    if (!createSwapchainObjects()) {
        vk_shutdown_locked();
        return false;
    }

    // Descriptor Set Layout & Pipeline Layout
    VkDescriptorSetLayoutBinding samplerBinding{};
    samplerBinding.binding = 0;
    samplerBinding.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    samplerBinding.descriptorCount = 1;
    samplerBinding.stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;

    VkDescriptorSetLayoutCreateInfo dslInfo{};
    dslInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    dslInfo.bindingCount = 1;
    dslInfo.pBindings = &samplerBinding;
    if (p_vkCreateDescriptorSetLayout(g_device, &dslInfo, nullptr, &g_descSetLayout) != VK_SUCCESS) {
        vk_shutdown_locked();
        return false;
    }

    VkPushConstantRange pcRange{};
    pcRange.stageFlags = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;
    pcRange.offset = 0;
    pcRange.size = sizeof(PushConstants);

    VkPipelineLayoutCreateInfo plInfo{};
    plInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    plInfo.setLayoutCount = 1;
    plInfo.pSetLayouts = &g_descSetLayout;
    plInfo.pushConstantRangeCount = 1;
    plInfo.pPushConstantRanges = &pcRange;
    if (p_vkCreatePipelineLayout(g_device, &plInfo, nullptr, &g_pipelineLayout) != VK_SUCCESS) {
        vk_shutdown_locked();
        return false;
    }

    // Shader Modules & Graphics Pipeline
    VkShaderModuleCreateInfo vsModInfo{};
    vsModInfo.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
    vsModInfo.codeSize = sizeof(VERT_SPV);
    vsModInfo.pCode = VERT_SPV;
    VkShaderModule vsMod = VK_NULL_HANDLE;
    if (p_vkCreateShaderModule(g_device, &vsModInfo, nullptr, &vsMod) != VK_SUCCESS) {
        vk_shutdown_locked();
        return false;
    }

    VkShaderModuleCreateInfo fsModInfo{};
    fsModInfo.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
    fsModInfo.codeSize = sizeof(FRAG_SPV);
    fsModInfo.pCode = FRAG_SPV;
    VkShaderModule fsMod = VK_NULL_HANDLE;
    if (p_vkCreateShaderModule(g_device, &fsModInfo, nullptr, &fsMod) != VK_SUCCESS) {
        p_vkDestroyShaderModule(g_device, vsMod, nullptr);
        vk_shutdown_locked();
        return false;
    }

    VkPipelineShaderStageCreateInfo stages[2]{};
    stages[0].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
    stages[0].module = vsMod;
    stages[0].pName = "main";
    stages[1].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
    stages[1].module = fsMod;
    stages[1].pName = "main";

    VkPipelineVertexInputStateCreateInfo vertIn{};
    vertIn.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;

    VkPipelineInputAssemblyStateCreateInfo inputAsm{};
    inputAsm.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
    inputAsm.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;

    VkPipelineViewportStateCreateInfo vpState{};
    vpState.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
    vpState.viewportCount = 1;
    vpState.scissorCount = 1;

    VkPipelineRasterizationStateCreateInfo rast{};
    rast.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
    rast.polygonMode = VK_POLYGON_MODE_FILL;
    rast.cullMode = VK_CULL_MODE_NONE;
    rast.frontFace = VK_FRONT_FACE_CLOCKWISE;
    rast.lineWidth = 1.0f;

    VkPipelineMultisampleStateCreateInfo msaa{};
    msaa.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
    msaa.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;

    VkPipelineColorBlendAttachmentState blendAtt{};
    blendAtt.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT |
                              VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;

    VkPipelineColorBlendStateCreateInfo blend{};
    blend.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
    blend.attachmentCount = 1;
    blend.pAttachments = &blendAtt;

    VkDynamicState dynStates[] = { VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR };
    VkPipelineDynamicStateCreateInfo dynInfo{};
    dynInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO;
    dynInfo.dynamicStateCount = 2;
    dynInfo.pDynamicStates = dynStates;

    VkGraphicsPipelineCreateInfo gpInfo{};
    gpInfo.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
    gpInfo.stageCount = 2;
    gpInfo.pStages = stages;
    gpInfo.pVertexInputState = &vertIn;
    gpInfo.pInputAssemblyState = &inputAsm;
    gpInfo.pViewportState = &vpState;
    gpInfo.pRasterizationState = &rast;
    gpInfo.pMultisampleState = &msaa;
    gpInfo.pColorBlendState = &blend;
    gpInfo.pDynamicState = &dynInfo;
    gpInfo.layout = g_pipelineLayout;
    gpInfo.renderPass = g_renderPass;

    VkResult gpRes = p_vkCreateGraphicsPipelines(g_device, VK_NULL_HANDLE, 1, &gpInfo, nullptr, &g_pipeline);
    p_vkDestroyShaderModule(g_device, fsMod, nullptr);
    p_vkDestroyShaderModule(g_device, vsMod, nullptr);
    if (gpRes != VK_SUCCESS) {
        VK_LOGE("vkCreateGraphicsPipelines gagal.");
        vk_shutdown_locked();
        return false;
    }

    // Staging Buffer
    VkBufferCreateInfo bufInfo{};
    bufInfo.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    bufInfo.size = STAGING_SIZE;
    bufInfo.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
    bufInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    if (p_vkCreateBuffer(g_device, &bufInfo, nullptr, &g_stagingBuf) != VK_SUCCESS) {
        vk_shutdown_locked();
        return false;
    }
    VkMemoryRequirements bufReq{};
    p_vkGetBufferMemoryRequirements(g_device, g_stagingBuf, &bufReq);
    uint32_t hostMemType = findMemoryType(bufReq.memoryTypeBits,
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    if (hostMemType == UINT32_MAX) {
        vk_shutdown_locked();
        return false;
    }
    VkMemoryAllocateInfo bufAlloc{};
    bufAlloc.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    bufAlloc.allocationSize = bufReq.size;
    bufAlloc.memoryTypeIndex = hostMemType;
    if (p_vkAllocateMemory(g_device, &bufAlloc, nullptr, &g_stagingMem) != VK_SUCCESS) {
        vk_shutdown_locked();
        return false;
    }
    p_vkBindBufferMemory(g_device, g_stagingBuf, g_stagingMem, 0);
    p_vkMapMemory(g_device, g_stagingMem, 0, STAGING_SIZE, 0, &g_stagingMapped);
    if (g_stagingMapped) std::memset(g_stagingMapped, 0, STAGING_SIZE);

    // PS1 Framebuffer Texture Image
    VkImageCreateInfo imgInfo{};
    imgInfo.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    imgInfo.imageType = VK_IMAGE_TYPE_2D;
    imgInfo.format = VK_FORMAT_R8G8B8A8_UNORM;
    imgInfo.extent = { MAX_TEX_W, MAX_TEX_H, 1 };
    imgInfo.mipLevels = 1;
    imgInfo.arrayLayers = 1;
    imgInfo.samples = VK_SAMPLE_COUNT_1_BIT;
    imgInfo.tiling = VK_IMAGE_TILING_OPTIMAL;
    imgInfo.usage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
    imgInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    imgInfo.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    if (p_vkCreateImage(g_device, &imgInfo, nullptr, &g_texImage) != VK_SUCCESS) {
        vk_shutdown_locked();
        return false;
    }
    VkMemoryRequirements imgReq{};
    p_vkGetImageMemoryRequirements(g_device, g_texImage, &imgReq);
    uint32_t devMemType = findMemoryType(imgReq.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    if (devMemType == UINT32_MAX) {
        devMemType = findMemoryType(imgReq.memoryTypeBits, 0);
    }
    VkMemoryAllocateInfo imgAlloc{};
    imgAlloc.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    imgAlloc.allocationSize = imgReq.size;
    imgAlloc.memoryTypeIndex = devMemType;
    if (p_vkAllocateMemory(g_device, &imgAlloc, nullptr, &g_texMem) != VK_SUCCESS) {
        vk_shutdown_locked();
        return false;
    }
    p_vkBindImageMemory(g_device, g_texImage, g_texMem, 0);

    VkImageViewCreateInfo texIvInfo{};
    texIvInfo.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    texIvInfo.image = g_texImage;
    texIvInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
    texIvInfo.format = VK_FORMAT_R8G8B8A8_UNORM;
    texIvInfo.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    texIvInfo.subresourceRange.levelCount = 1;
    texIvInfo.subresourceRange.layerCount = 1;
    if (p_vkCreateImageView(g_device, &texIvInfo, nullptr, &g_texView) != VK_SUCCESS) {
        vk_shutdown_locked();
        return false;
    }

    // Samplers (Nearest & Linear)
    VkSamplerCreateInfo sampInfo{};
    sampInfo.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
    sampInfo.magFilter = VK_FILTER_NEAREST;
    sampInfo.minFilter = VK_FILTER_NEAREST;
    sampInfo.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    sampInfo.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    sampInfo.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    p_vkCreateSampler(g_device, &sampInfo, nullptr, &g_samplerNearest);

    sampInfo.magFilter = VK_FILTER_LINEAR;
    sampInfo.minFilter = VK_FILTER_LINEAR;
    p_vkCreateSampler(g_device, &sampInfo, nullptr, &g_samplerLinear);

    // Descriptor Pool & 2 Descriptor Sets
    VkDescriptorPoolSize poolSize{ VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 2 };
    VkDescriptorPoolCreateInfo dpInfo{};
    dpInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    dpInfo.maxSets = 2;
    dpInfo.poolSizeCount = 1;
    dpInfo.pPoolSizes = &poolSize;
    if (p_vkCreateDescriptorPool(g_device, &dpInfo, nullptr, &g_descPool) != VK_SUCCESS) {
        vk_shutdown_locked();
        return false;
    }

    VkDescriptorSetLayout layouts[2] = { g_descSetLayout, g_descSetLayout };
    VkDescriptorSet sets[2] = { VK_NULL_HANDLE, VK_NULL_HANDLE };
    VkDescriptorSetAllocateInfo dsAlloc{};
    dsAlloc.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    dsAlloc.descriptorPool = g_descPool;
    dsAlloc.descriptorSetCount = 2;
    dsAlloc.pSetLayouts = layouts;
    if (p_vkAllocateDescriptorSets(g_device, &dsAlloc, sets) != VK_SUCCESS) {
        vk_shutdown_locked();
        return false;
    }
    g_descSetNearest = sets[0];
    g_descSetLinear = sets[1];

    VkDescriptorImageInfo imgDescNear{ g_samplerNearest, g_texView, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
    VkDescriptorImageInfo imgDescLin{ g_samplerLinear, g_texView, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
    VkWriteDescriptorSet writes[2]{};
    writes[0].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    writes[0].dstSet = g_descSetNearest;
    writes[0].dstBinding = 0;
    writes[0].descriptorCount = 1;
    writes[0].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    writes[0].pImageInfo = &imgDescNear;

    writes[1].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    writes[1].dstSet = g_descSetLinear;
    writes[1].dstBinding = 0;
    writes[1].descriptorCount = 1;
    writes[1].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    writes[1].pImageInfo = &imgDescLin;
    p_vkUpdateDescriptorSets(g_device, 2, writes, 0, nullptr);

    // Command Pool, Command Buffer, Sync Objects
    VkCommandPoolCreateInfo cpInfo{};
    cpInfo.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    cpInfo.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    cpInfo.queueFamilyIndex = g_queueFamily;
    if (p_vkCreateCommandPool(g_device, &cpInfo, nullptr, &g_cmdPool) != VK_SUCCESS) {
        vk_shutdown_locked();
        return false;
    }

    VkCommandBufferAllocateInfo cbAlloc{};
    cbAlloc.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    cbAlloc.commandPool = g_cmdPool;
    cbAlloc.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    cbAlloc.commandBufferCount = 1;
    p_vkAllocateCommandBuffers(g_device, &cbAlloc, &g_cmdBuf);

    VkSemaphoreCreateInfo semInfo{};
    semInfo.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
    p_vkCreateSemaphore(g_device, &semInfo, nullptr, &g_semImgAvail);
    p_vkCreateSemaphore(g_device, &semInfo, nullptr, &g_semRenderDone);

    VkFenceCreateInfo fenceInfo{};
    fenceInfo.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
    fenceInfo.flags = VK_FENCE_CREATE_SIGNALED_BIT;
    p_vkCreateFence(g_device, &fenceInfo, nullptr, &g_fenceInFlight);

    g_needSwapchainRecreate = false;
    g_vkReady = true;
    VK_LOGI("Vulkan 1.0 Hardware Renderer aktif (%ux%u)", g_swapExtent.width, g_swapExtent.height);
    return true;
}

void vk_resize(int width, int height) {
    std::lock_guard<std::mutex> lock(g_vkMutex);
    if (width > 0 && height > 0) {
        g_reqWidth = width;
        g_reqHeight = height;
        g_needSwapchainRecreate = true;
    }
}

void vk_render_frame(const uint32_t* rgbaBuffer, int texWidth, int texHeight) {
    std::lock_guard<std::mutex> lock(g_vkMutex);
    if (!g_vkReady || !rgbaBuffer || !g_stagingMapped || texWidth <= 0 || texHeight <= 0) return;

    uint32_t w = std::min<uint32_t>(static_cast<uint32_t>(texWidth), MAX_TEX_W);
    uint32_t h = std::min<uint32_t>(static_cast<uint32_t>(texHeight), MAX_TEX_H);

    if (g_needSwapchainRecreate) {
        p_vkDeviceWaitIdle(g_device);
        destroySwapchainObjects();
        if (!createSwapchainObjects()) return;
        g_needSwapchainRecreate = false;
    }

    p_vkWaitForFences(g_device, 1, &g_fenceInFlight, VK_TRUE, UINT64_MAX);

    uint32_t imgIdx = 0;
    VkResult acq = p_vkAcquireNextImageKHR(g_device, g_swapchain, UINT64_MAX, g_semImgAvail, VK_NULL_HANDLE, &imgIdx);
    if (acq == VK_ERROR_OUT_OF_DATE_KHR) {
        g_needSwapchainRecreate = true;
        return;
    } else if (acq != VK_SUCCESS && acq != VK_SUBOPTIMAL_KHR) {
        return;
    }

    p_vkResetFences(g_device, 1, &g_fenceInFlight);

    if (w == static_cast<uint32_t>(texWidth)) {
        std::memcpy(g_stagingMapped, rgbaBuffer, static_cast<size_t>(w) * h * 4);
    } else {
        auto* dst = static_cast<uint8_t*>(g_stagingMapped);
        const auto* src = reinterpret_cast<const uint8_t*>(rgbaBuffer);
        for (uint32_t y = 0; y < h; ++y) {
            std::memcpy(dst + y * w * 4, src + y * texWidth * 4, w * 4);
        }
    }

    p_vkResetCommandBuffer(g_cmdBuf, 0);
    VkCommandBufferBeginInfo beginInfo{};
    beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    p_vkBeginCommandBuffer(g_cmdBuf, &beginInfo);

    // Barrier 1: Image -> TRANSFER_DST_OPTIMAL
    VkImageMemoryBarrier toTransfer{};
    toTransfer.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    toTransfer.srcAccessMask = 0;
    toTransfer.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    toTransfer.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    toTransfer.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    toTransfer.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    toTransfer.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    toTransfer.image = g_texImage;
    toTransfer.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    toTransfer.subresourceRange.levelCount = 1;
    toTransfer.subresourceRange.layerCount = 1;
    p_vkCmdPipelineBarrier(g_cmdBuf, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
                           0, 0, nullptr, 0, nullptr, 1, &toTransfer);

    VkBufferImageCopy region{};
    region.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    region.imageSubresource.layerCount = 1;
    region.imageExtent = { w, h, 1 };
    p_vkCmdCopyBufferToImage(g_cmdBuf, g_stagingBuf, g_texImage, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);

    // Barrier 2: Image -> SHADER_READ_ONLY_OPTIMAL
    VkImageMemoryBarrier toShader{};
    toShader.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    toShader.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    toShader.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
    toShader.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    toShader.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    toShader.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    toShader.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    toShader.image = g_texImage;
    toShader.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    toShader.subresourceRange.levelCount = 1;
    toShader.subresourceRange.layerCount = 1;
    p_vkCmdPipelineBarrier(g_cmdBuf, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                           0, 0, nullptr, 0, nullptr, 1, &toShader);

    VkClearValue clearVal{};
    clearVal.color = {{ 0.0f, 0.0f, 0.0f, 1.0f }};

    VkRenderPassBeginInfo rpBegin{};
    rpBegin.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
    rpBegin.renderPass = g_renderPass;
    rpBegin.framebuffer = g_framebuffers[imgIdx];
    rpBegin.renderArea.extent = g_swapExtent;
    rpBegin.clearValueCount = 1;
    rpBegin.pClearValues = &clearVal;

    p_vkCmdBeginRenderPass(g_cmdBuf, &rpBegin, VK_SUBPASS_CONTENTS_INLINE);
    p_vkCmdBindPipeline(g_cmdBuf, VK_PIPELINE_BIND_POINT_GRAPHICS, g_pipeline);

    VkDescriptorSet activeSet = (video_get_filter_mode() == 1) ? g_descSetLinear : g_descSetNearest;
    p_vkCmdBindDescriptorSets(g_cmdBuf, VK_PIPELINE_BIND_POINT_GRAPHICS, g_pipelineLayout, 0, 1, &activeSet, 0, nullptr);

    float uScale = static_cast<float>(w) / static_cast<float>(MAX_TEX_W);
    float vScale = static_cast<float>(h) / static_cast<float>(MAX_TEX_H);

    // Map active sub-rect via viewport/UV scale: scale quad coords so [0..uScale] maps to [-1..1]
    float aspectX = 1.0f;
    float aspectY = 1.0f;
    if (video_get_aspect_mode() == 0 && g_swapExtent.width > 0 && g_swapExtent.height > 0) {
        float surfAspect = static_cast<float>(g_swapExtent.width) / static_cast<float>(g_swapExtent.height);
        const float targetAspect = 4.0f / 3.0f;
        if (surfAspect > targetAspect) {
            aspectX = targetAspect / surfAspect;
        } else {
            aspectY = surfAspect / targetAspect;
        }
    }

    // Viewport crops excess texture atlas cleanly when combined with UV scale
    float vpW = static_cast<float>(g_swapExtent.width) * aspectX;
    float vpH = static_cast<float>(g_swapExtent.height) * aspectY;
    float vpX = (static_cast<float>(g_swapExtent.width) - vpW) * 0.5f;
    float vpY = (static_cast<float>(g_swapExtent.height) - vpH) * 0.5f;

    VkViewport vp{ vpX, vpY, vpW, vpH, 0.0f, 1.0f };
    VkRect2D scissor{
        { static_cast<int32_t>(vpX), static_cast<int32_t>(vpY) },
        { static_cast<uint32_t>(vpW), static_cast<uint32_t>(vpH) }
    };
    p_vkCmdSetViewport(g_cmdBuf, 0, 1, &vp);
    p_vkCmdSetScissor(g_cmdBuf, 0, 1, &scissor);

    PushConstants pc{ uScale, vScale, video_get_crt_scanline() ? 1.0f : 0.0f, 0.0f };
    p_vkCmdPushConstants(g_cmdBuf, g_pipelineLayout,
                         VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
                         0, sizeof(PushConstants), &pc);

    p_vkCmdDraw(g_cmdBuf, 3, 1, 0, 0);
    p_vkCmdEndRenderPass(g_cmdBuf);
    p_vkEndCommandBuffer(g_cmdBuf);

    VkPipelineStageFlags waitStage = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    VkSubmitInfo subInfo{};
    subInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    subInfo.waitSemaphoreCount = 1;
    subInfo.pWaitSemaphores = &g_semImgAvail;
    subInfo.pWaitDstStageMask = &waitStage;
    subInfo.commandBufferCount = 1;
    subInfo.pCommandBuffers = &g_cmdBuf;
    subInfo.signalSemaphoreCount = 1;
    subInfo.pSignalSemaphores = &g_semRenderDone;
    p_vkQueueSubmit(g_queue, 1, &subInfo, g_fenceInFlight);

    VkPresentInfoKHR presInfo{};
    presInfo.sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR;
    presInfo.waitSemaphoreCount = 1;
    presInfo.pWaitSemaphores = &g_semRenderDone;
    presInfo.swapchainCount = 1;
    presInfo.pSwapchains = &g_swapchain;
    presInfo.pImageIndices = &imgIdx;
    VkResult pres = p_vkQueuePresentKHR(g_queue, &presInfo);
    if (pres == VK_ERROR_OUT_OF_DATE_KHR || pres == VK_SUBOPTIMAL_KHR) {
        g_needSwapchainRecreate = true;
    }
}

void vk_shutdown() {
    std::lock_guard<std::mutex> lock(g_vkMutex);
    vk_shutdown_locked();
}
