#include "vk_presenter.hpp"
#include "generated/composite_frag_spv.hpp"
#include "generated/composite_vert_spv.hpp"

#include <algorithm>
#include <array>
#include <cstdlib>
#include <cstring>
#include <dlfcn.h>
#include <string>
#include <unistd.h>

#ifndef GL_READ_FRAMEBUFFER
#define GL_READ_FRAMEBUFFER                0x8CA8
#define GL_DRAW_FRAMEBUFFER                0x8CA9
#define GL_READ_FRAMEBUFFER_BINDING        0x8CAA
#define GL_DRAW_FRAMEBUFFER_BINDING        0x8CA6
#define GL_COLOR_ATTACHMENT0               0x8CE0
#define GL_FRAMEBUFFER_COMPLETE            0x8CD5
#define GL_RGBA16F                         0x881A
#define GL_RGBA8                           0x8058
#define GL_HALF_FLOAT                      0x140B
#define GL_PIXEL_PACK_BUFFER               0x88EB
#define GL_PIXEL_PACK_BUFFER_BINDING       0x88ED
#define GL_STREAM_READ                     0x88E1
#define GL_READ_ONLY                       0x88B8
#endif

#ifndef GL_NUM_EXTENSIONS
#define GL_NUM_EXTENSIONS                  0x821D
#endif
#ifndef GL_NUM_DEVICE_UUIDS_EXT
#define GL_NUM_DEVICE_UUIDS_EXT            0x9596
#endif
#ifndef GL_DEVICE_UUID_EXT
#define GL_DEVICE_UUID_EXT                 0x9597
#endif
#ifndef GL_DRIVER_UUID_EXT
#define GL_DRIVER_UUID_EXT                 0x9598
#endif
#ifndef GL_UUID_SIZE_EXT
#define GL_UUID_SIZE_EXT                   16
#endif
#ifndef GL_HANDLE_TYPE_OPAQUE_FD_EXT
#define GL_HANDLE_TYPE_OPAQUE_FD_EXT       0x9586
#define GL_DEDICATED_MEMORY_OBJECT_EXT     0x9581
#define GL_TEXTURE_TILING_EXT              0x9580
#define GL_OPTIMAL_TILING_EXT              0x9584
#define GL_LAYOUT_GENERAL_EXT              0x958D
#endif

namespace omwhdr
{
    struct VkProcs
    {
        PFN_vkGetInstanceProcAddr vkGetInstanceProcAddr = nullptr;
        PFN_vkCreateInstance vkCreateInstance = nullptr;
        PFN_vkDestroyInstance vkDestroyInstance = nullptr;
        PFN_vkEnumerateInstanceExtensionProperties vkEnumerateInstanceExtensionProperties = nullptr;
        PFN_vkEnumeratePhysicalDevices vkEnumeratePhysicalDevices = nullptr;
        PFN_vkGetPhysicalDeviceProperties vkGetPhysicalDeviceProperties = nullptr;
        PFN_vkGetPhysicalDeviceProperties2 vkGetPhysicalDeviceProperties2 = nullptr;
        PFN_vkGetPhysicalDeviceImageFormatProperties2 vkGetPhysicalDeviceImageFormatProperties2 = nullptr;
        PFN_vkGetPhysicalDeviceMemoryProperties vkGetPhysicalDeviceMemoryProperties = nullptr;
        PFN_vkGetPhysicalDeviceQueueFamilyProperties vkGetPhysicalDeviceQueueFamilyProperties = nullptr;
        PFN_vkEnumerateDeviceExtensionProperties vkEnumerateDeviceExtensionProperties = nullptr;
        PFN_vkCreateDevice vkCreateDevice = nullptr;
        PFN_vkDestroyDevice vkDestroyDevice = nullptr;
        PFN_vkGetDeviceProcAddr vkGetDeviceProcAddr = nullptr;
        PFN_vkGetDeviceQueue vkGetDeviceQueue = nullptr;
        PFN_vkDeviceWaitIdle vkDeviceWaitIdle = nullptr;
        PFN_vkQueueWaitIdle vkQueueWaitIdle = nullptr;

        PFN_vkDestroySurfaceKHR vkDestroySurfaceKHR = nullptr;
        PFN_vkGetPhysicalDeviceSurfaceSupportKHR vkGetPhysicalDeviceSurfaceSupportKHR = nullptr;
        PFN_vkGetPhysicalDeviceSurfaceCapabilitiesKHR vkGetPhysicalDeviceSurfaceCapabilitiesKHR = nullptr;
        PFN_vkGetPhysicalDeviceSurfaceFormatsKHR vkGetPhysicalDeviceSurfaceFormatsKHR = nullptr;
        PFN_vkGetPhysicalDeviceSurfacePresentModesKHR vkGetPhysicalDeviceSurfacePresentModesKHR = nullptr;

        PFN_vkCreateSwapchainKHR vkCreateSwapchainKHR = nullptr;
        PFN_vkDestroySwapchainKHR vkDestroySwapchainKHR = nullptr;
        PFN_vkGetSwapchainImagesKHR vkGetSwapchainImagesKHR = nullptr;
        PFN_vkAcquireNextImageKHR vkAcquireNextImageKHR = nullptr;
        PFN_vkQueuePresentKHR vkQueuePresentKHR = nullptr;
        PFN_vkGetMemoryFdKHR vkGetMemoryFdKHR = nullptr;
        PFN_vkGetSemaphoreFdKHR vkGetSemaphoreFdKHR = nullptr;
        PFN_vkSetHdrMetadataEXT vkSetHdrMetadataEXT = nullptr;

        PFN_vkCreateImage vkCreateImage = nullptr;
        PFN_vkDestroyImage vkDestroyImage = nullptr;
        PFN_vkGetImageMemoryRequirements vkGetImageMemoryRequirements = nullptr;
        PFN_vkBindImageMemory vkBindImageMemory = nullptr;
        PFN_vkCreateImageView vkCreateImageView = nullptr;
        PFN_vkDestroyImageView vkDestroyImageView = nullptr;
        PFN_vkCreateBuffer vkCreateBuffer = nullptr;
        PFN_vkDestroyBuffer vkDestroyBuffer = nullptr;
        PFN_vkGetBufferMemoryRequirements vkGetBufferMemoryRequirements = nullptr;
        PFN_vkBindBufferMemory vkBindBufferMemory = nullptr;
        PFN_vkAllocateMemory vkAllocateMemory = nullptr;
        PFN_vkFreeMemory vkFreeMemory = nullptr;
        PFN_vkMapMemory vkMapMemory = nullptr;
        PFN_vkUnmapMemory vkUnmapMemory = nullptr;

        PFN_vkCreateSampler vkCreateSampler = nullptr;
        PFN_vkDestroySampler vkDestroySampler = nullptr;
        PFN_vkCreateRenderPass vkCreateRenderPass = nullptr;
        PFN_vkDestroyRenderPass vkDestroyRenderPass = nullptr;
        PFN_vkCreateFramebuffer vkCreateFramebuffer = nullptr;
        PFN_vkDestroyFramebuffer vkDestroyFramebuffer = nullptr;
        PFN_vkCreateShaderModule vkCreateShaderModule = nullptr;
        PFN_vkDestroyShaderModule vkDestroyShaderModule = nullptr;
        PFN_vkCreateDescriptorSetLayout vkCreateDescriptorSetLayout = nullptr;
        PFN_vkDestroyDescriptorSetLayout vkDestroyDescriptorSetLayout = nullptr;
        PFN_vkCreatePipelineLayout vkCreatePipelineLayout = nullptr;
        PFN_vkDestroyPipelineLayout vkDestroyPipelineLayout = nullptr;
        PFN_vkCreateGraphicsPipelines vkCreateGraphicsPipelines = nullptr;
        PFN_vkDestroyPipeline vkDestroyPipeline = nullptr;
        PFN_vkCreateDescriptorPool vkCreateDescriptorPool = nullptr;
        PFN_vkDestroyDescriptorPool vkDestroyDescriptorPool = nullptr;
        PFN_vkAllocateDescriptorSets vkAllocateDescriptorSets = nullptr;
        PFN_vkUpdateDescriptorSets vkUpdateDescriptorSets = nullptr;

        PFN_vkCreateCommandPool vkCreateCommandPool = nullptr;
        PFN_vkDestroyCommandPool vkDestroyCommandPool = nullptr;
        PFN_vkAllocateCommandBuffers vkAllocateCommandBuffers = nullptr;
        PFN_vkResetCommandBuffer vkResetCommandBuffer = nullptr;
        PFN_vkBeginCommandBuffer vkBeginCommandBuffer = nullptr;
        PFN_vkEndCommandBuffer vkEndCommandBuffer = nullptr;
        PFN_vkCmdPipelineBarrier vkCmdPipelineBarrier = nullptr;
        PFN_vkCmdCopyBufferToImage vkCmdCopyBufferToImage = nullptr;
        PFN_vkCmdBeginRenderPass vkCmdBeginRenderPass = nullptr;
        PFN_vkCmdEndRenderPass vkCmdEndRenderPass = nullptr;
        PFN_vkCmdBindPipeline vkCmdBindPipeline = nullptr;
        PFN_vkCmdBindDescriptorSets vkCmdBindDescriptorSets = nullptr;
        PFN_vkCmdPushConstants vkCmdPushConstants = nullptr;
        PFN_vkCmdSetViewport vkCmdSetViewport = nullptr;
        PFN_vkCmdSetScissor vkCmdSetScissor = nullptr;
        PFN_vkCmdDraw vkCmdDraw = nullptr;

        PFN_vkCreateSemaphore vkCreateSemaphore = nullptr;
        PFN_vkDestroySemaphore vkDestroySemaphore = nullptr;
        PFN_vkCreateFence vkCreateFence = nullptr;
        PFN_vkDestroyFence vkDestroyFence = nullptr;
        PFN_vkWaitForFences vkWaitForFences = nullptr;
        PFN_vkResetFences vkResetFences = nullptr;
        PFN_vkQueueSubmit vkQueueSubmit = nullptr;
    };

    namespace
    {
        constexpr uint64_t kWaitTimeoutNs = 1000000000ULL; // 1 second finite timeout

        struct PushConstants
        {
            float fallbackUiNits;
            float fallbackSdrNits;
            uint32_t sceneIsLinearHdr;
            uint32_t hasUiOverlay;
            uint32_t outMode;
            float scenePaperWhiteNits;
        };

        const char* ColorSpaceName(VkColorSpaceKHR cs)
        {
            switch (cs)
            {
            case VK_COLOR_SPACE_EXTENDED_SRGB_LINEAR_EXT: return "EXTENDED_SRGB_LINEAR (scRGB)";
            case VK_COLOR_SPACE_HDR10_ST2084_EXT:         return "HDR10_ST2084 (BT.2020 PQ)";
            case VK_COLOR_SPACE_SRGB_NONLINEAR_KHR:       return "SRGB_NONLINEAR (SDR)";
            default:                                      return "OTHER";
            }
        }

        const char* PresentModeName(VkPresentModeKHR pm)
        {
            switch (pm)
            {
            case VK_PRESENT_MODE_IMMEDIATE_KHR: return "IMMEDIATE";
            case VK_PRESENT_MODE_MAILBOX_KHR:   return "MAILBOX";
            case VK_PRESENT_MODE_FIFO_KHR:      return "FIFO";
            default:                            return "OTHER";
            }
        }

        bool HasGlExtension(const GlInteropProcs& gl, const char* target)
        {
            if (gl.glGetIntegerv && gl.glGetStringi)
            {
                GLint count = 0;
                gl.glGetError();
                gl.glGetIntegerv(GL_NUM_EXTENSIONS, &count);
                if (gl.glGetError() == GL_NO_ERROR && count > 0)
                {
                    for (GLint i = 0; i < count; ++i)
                    {
                        const char* ext = reinterpret_cast<const char*>(gl.glGetStringi(GL_EXTENSIONS, static_cast<GLuint>(i)));
                        if (ext && std::strcmp(ext, target) == 0)
                            return true;
                    }
                    return false;
                }
            }
            if (gl.glGetString)
            {
                const char* all = reinterpret_cast<const char*>(gl.glGetString(GL_EXTENSIONS));
                if (!all)
                    return false;
                const size_t tlen = std::strlen(target);
                const char* p = all;
                while ((p = std::strstr(p, target)) != nullptr)
                {
                    const bool startOk = (p == all || p[-1] == ' ');
                    const bool endOk = (p[tlen] == '\0' || p[tlen] == ' ');
                    if (startOk && endOk)
                        return true;
                    p += tlen;
                }
            }
            return false;
        }
    }

    VkHdrPresenter::~VkHdrPresenter()
    {
        Shutdown(nullptr);
    }

    bool VkHdrPresenter::ProbeVulkanSurfaceSupport(const SdlVulkanTarget& target, bool allowSoftwareVulkan)
    {
        if (!target.window || !target.getInstanceExtensions || !target.createSurface)
            return false;

        const bool allowCpu = allowSoftwareVulkan ||
            (std::getenv("OPENMW_HDR_ALLOW_SOFTWARE") != nullptr && std::getenv("OPENMW_HDR_ALLOW_SOFTWARE")[0] == '1');

        unsigned int extCount = 0;
        if (!target.getInstanceExtensions(target.window, &extCount, nullptr) || extCount == 0)
            return false;
        std::vector<const char*> exts(extCount);
        if (!target.getInstanceExtensions(target.window, &extCount, exts.data()))
            return false;

        void* lib = dlopen("libvulkan.so.1", RTLD_NOW | RTLD_LOCAL);
        if (!lib)
            return false;

        auto getProc = reinterpret_cast<PFN_vkGetInstanceProcAddr>(dlsym(lib, "vkGetInstanceProcAddr"));
        auto createInst = getProc ? reinterpret_cast<PFN_vkCreateInstance>(getProc(VK_NULL_HANDLE, "vkCreateInstance")) : nullptr;
        if (!createInst)
        {
            dlclose(lib);
            return false;
        }

        VkApplicationInfo appInfo{};
        appInfo.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
        appInfo.pApplicationName = "OpenMW True HDR Probe";
        appInfo.apiVersion = VK_API_VERSION_1_1;

        VkInstanceCreateInfo ci{};
        ci.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
        ci.pApplicationInfo = &appInfo;
        ci.enabledExtensionCount = static_cast<uint32_t>(exts.size());
        ci.ppEnabledExtensionNames = exts.data();

        VkInstance inst = VK_NULL_HANDLE;
        bool ok = false;
        if (createInst(&ci, nullptr, &inst) == VK_SUCCESS && inst != VK_NULL_HANDLE)
        {
            auto destroyInst = reinterpret_cast<PFN_vkDestroyInstance>(getProc(inst, "vkDestroyInstance"));
            auto destroySurf = reinterpret_cast<PFN_vkDestroySurfaceKHR>(getProc(inst, "vkDestroySurfaceKHR"));
            auto enumDevs = reinterpret_cast<PFN_vkEnumeratePhysicalDevices>(getProc(inst, "vkEnumeratePhysicalDevices"));
            auto getProps = reinterpret_cast<PFN_vkGetPhysicalDeviceProperties>(getProc(inst, "vkGetPhysicalDeviceProperties"));
            auto getQProps = reinterpret_cast<PFN_vkGetPhysicalDeviceQueueFamilyProperties>(getProc(inst, "vkGetPhysicalDeviceQueueFamilyProperties"));
            auto getSurfSupp = reinterpret_cast<PFN_vkGetPhysicalDeviceSurfaceSupportKHR>(getProc(inst, "vkGetPhysicalDeviceSurfaceSupportKHR"));
            auto getSurfFmts = reinterpret_cast<PFN_vkGetPhysicalDeviceSurfaceFormatsKHR>(getProc(inst, "vkGetPhysicalDeviceSurfaceFormatsKHR"));

            VkSurfaceKHR surf = VK_NULL_HANDLE;
            if (target.createSurface(target.window, inst, &surf) && surf != VK_NULL_HANDLE &&
                enumDevs && getProps && getQProps && getSurfSupp && getSurfFmts)
            {
                uint32_t devCount = 0;
                if (enumDevs(inst, &devCount, nullptr) == VK_SUCCESS && devCount > 0)
                {
                    std::vector<VkPhysicalDevice> devs(devCount);
                    if (enumDevs(inst, &devCount, devs.data()) == VK_SUCCESS)
                    {
                        for (VkPhysicalDevice pd : devs)
                        {
                            VkPhysicalDeviceProperties props{};
                            getProps(pd, &props);
                            if (!allowCpu && props.deviceType == VK_PHYSICAL_DEVICE_TYPE_CPU)
                                continue;

                            uint32_t qCount = 0;
                            getQProps(pd, &qCount, nullptr);
                            std::vector<VkQueueFamilyProperties> qProps(qCount);
                            getQProps(pd, &qCount, qProps.data());
                            bool hasPresentGraphics = false;
                            for (uint32_t q = 0; q < qCount; ++q)
                            {
                                VkBool32 present = VK_FALSE;
                                if ((qProps[q].queueFlags & VK_QUEUE_GRAPHICS_BIT) &&
                                    getSurfSupp(pd, q, surf, &present) == VK_SUCCESS && present)
                                {
                                    hasPresentGraphics = true;
                                    break;
                                }
                            }
                            if (!hasPresentGraphics)
                                continue;

                            uint32_t fmtCount = 0;
                            if (getSurfFmts(pd, surf, &fmtCount, nullptr) == VK_SUCCESS && fmtCount > 0)
                            {
                                ok = true;
                                break;
                            }
                        }
                    }
                }
                if (destroySurf)
                    destroySurf(inst, surf, nullptr);
            }
            if (destroyInst)
                destroyInst(inst, nullptr);
        }

        dlclose(lib);
        return ok;
    }

    const char* VkHdrPresenter::BackendName() const
    {
        switch (mBackend)
        {
        case VkTransferBackend::ExtMemoryFd: return "GL_EXT_memory_object_fd (zero-copy)";
        case VkTransferBackend::Pbo:         return "Async PBO -> Vulkan staging";
        default:                             return "None";
        }
    }

    bool VkHdrPresenter::LoadVulkanLibrary()
    {
        if (mVkLib && mVk)
            return true;
        mVkLib = dlopen("libvulkan.so.1", RTLD_NOW | RTLD_LOCAL);
        if (!mVkLib)
        {
            LogError("[Linux] Failed to load libvulkan.so.1: %s", dlerror());
            return false;
        }
        mVk = new VkProcs();
        mVk->vkGetInstanceProcAddr = reinterpret_cast<PFN_vkGetInstanceProcAddr>(dlsym(mVkLib, "vkGetInstanceProcAddr"));
        if (!mVk->vkGetInstanceProcAddr)
            return false;
        auto loadGlobal = [&](auto& dst, const char* name) {
            dst = reinterpret_cast<std::remove_reference_t<decltype(dst)>>(mVk->vkGetInstanceProcAddr(VK_NULL_HANDLE, name));
        };
        loadGlobal(mVk->vkCreateInstance, "vkCreateInstance");
        loadGlobal(mVk->vkEnumerateInstanceExtensionProperties, "vkEnumerateInstanceExtensionProperties");
        return mVk->vkCreateInstance != nullptr;
    }

    bool VkHdrPresenter::CreateInstanceAndSurface(const SdlVulkanTarget& target)
    {
        if (!target.window || !target.getInstanceExtensions || !target.createSurface)
        {
            LogError("[Linux] Missing SDL2 Vulkan surface functions.");
            return false;
        }

        unsigned int sdlExtCount = 0;
        if (!target.getInstanceExtensions(target.window, &sdlExtCount, nullptr) || sdlExtCount == 0)
        {
            LogError("[Linux] SDL_Vulkan_GetInstanceExtensions count query failed.");
            return false;
        }
        std::vector<const char*> exts(sdlExtCount);
        if (!target.getInstanceExtensions(target.window, &sdlExtCount, exts.data()))
        {
            LogError("[Linux] SDL_Vulkan_GetInstanceExtensions list query failed.");
            return false;
        }

        uint32_t availCount = 0;
        mVk->vkEnumerateInstanceExtensionProperties(nullptr, &availCount, nullptr);
        std::vector<VkExtensionProperties> avail(availCount);
        mVk->vkEnumerateInstanceExtensionProperties(nullptr, &availCount, avail.data());

        auto hasAvail = [&](const char* name) {
            for (const auto& e : avail)
                if (std::strcmp(e.extensionName, name) == 0)
                    return true;
            return false;
        };
        auto addIfMissing = [&](const char* name) {
            for (const char* e : exts)
                if (std::strcmp(e, name) == 0)
                    return;
            exts.push_back(name);
        };

        if (hasAvail(VK_EXT_SWAPCHAIN_COLOR_SPACE_EXTENSION_NAME))
            addIfMissing(VK_EXT_SWAPCHAIN_COLOR_SPACE_EXTENSION_NAME);
        else
            LogWarn("[Linux] Vulkan instance lacks %s; HDR swapchain may be unavailable.", VK_EXT_SWAPCHAIN_COLOR_SPACE_EXTENSION_NAME);

        if (hasAvail(VK_KHR_GET_PHYSICAL_DEVICE_PROPERTIES_2_EXTENSION_NAME))
            addIfMissing(VK_KHR_GET_PHYSICAL_DEVICE_PROPERTIES_2_EXTENSION_NAME);

        VkApplicationInfo appInfo{};
        appInfo.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
        appInfo.pApplicationName = "OpenMW True HDR";
        appInfo.applicationVersion = VK_MAKE_VERSION(1, 4, 0);
        appInfo.apiVersion = VK_API_VERSION_1_1;

        VkInstanceCreateInfo ci{};
        ci.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
        ci.pApplicationInfo = &appInfo;
        ci.enabledExtensionCount = static_cast<uint32_t>(exts.size());
        ci.ppEnabledExtensionNames = exts.data();

        VkResult r = mVk->vkCreateInstance(&ci, nullptr, &mInstance);
        if (r != VK_SUCCESS)
        {
            LogError("[Linux] vkCreateInstance failed (%d)", static_cast<int>(r));
            return false;
        }

        auto loadInst = [&](auto& dst, const char* name) {
            dst = reinterpret_cast<std::remove_reference_t<decltype(dst)>>(mVk->vkGetInstanceProcAddr(mInstance, name));
        };
        loadInst(mVk->vkDestroyInstance, "vkDestroyInstance");
        loadInst(mVk->vkEnumeratePhysicalDevices, "vkEnumeratePhysicalDevices");
        loadInst(mVk->vkGetPhysicalDeviceProperties, "vkGetPhysicalDeviceProperties");
        loadInst(mVk->vkGetPhysicalDeviceProperties2, "vkGetPhysicalDeviceProperties2");
        loadInst(mVk->vkGetPhysicalDeviceImageFormatProperties2, "vkGetPhysicalDeviceImageFormatProperties2");
        loadInst(mVk->vkGetPhysicalDeviceMemoryProperties, "vkGetPhysicalDeviceMemoryProperties");
        loadInst(mVk->vkGetPhysicalDeviceQueueFamilyProperties, "vkGetPhysicalDeviceQueueFamilyProperties");
        loadInst(mVk->vkEnumerateDeviceExtensionProperties, "vkEnumerateDeviceExtensionProperties");
        loadInst(mVk->vkCreateDevice, "vkCreateDevice");
        loadInst(mVk->vkGetDeviceProcAddr, "vkGetDeviceProcAddr");
        loadInst(mVk->vkDestroySurfaceKHR, "vkDestroySurfaceKHR");
        loadInst(mVk->vkGetPhysicalDeviceSurfaceSupportKHR, "vkGetPhysicalDeviceSurfaceSupportKHR");
        loadInst(mVk->vkGetPhysicalDeviceSurfaceCapabilitiesKHR, "vkGetPhysicalDeviceSurfaceCapabilitiesKHR");
        loadInst(mVk->vkGetPhysicalDeviceSurfaceFormatsKHR, "vkGetPhysicalDeviceSurfaceFormatsKHR");
        loadInst(mVk->vkGetPhysicalDeviceSurfacePresentModesKHR, "vkGetPhysicalDeviceSurfacePresentModesKHR");

        if (!target.createSurface(target.window, mInstance, &mSurface) || mSurface == VK_NULL_HANDLE)
        {
            LogError("[Linux] SDL_Vulkan_CreateSurface failed.");
            return false;
        }
        return true;
    }

    bool VkHdrPresenter::SelectPhysicalDeviceAndCreateDevice(const GlInteropProcs& gl)
    {
        uint32_t devCount = 0;
        mVk->vkEnumeratePhysicalDevices(mInstance, &devCount, nullptr);
        if (devCount == 0)
        {
            LogError("[Linux] No Vulkan physical devices found.");
            return false;
        }
        std::vector<VkPhysicalDevice> devs(devCount);
        mVk->vkEnumeratePhysicalDevices(mInstance, &devCount, devs.data());

        // Collect all GL device UUIDs + driver UUID (spec requires both to match for FD interop).
        std::vector<std::array<uint8_t, GL_UUID_SIZE_EXT>> glDeviceUuids;
        std::array<uint8_t, GL_UUID_SIZE_EXT> glDriverUuid{};
        bool hasGlUuids = false;

        if (HasGlExtension(gl, "GL_EXT_memory_object") && gl.glGetUnsignedBytei_vEXT && gl.glGetUnsignedBytevEXT && gl.glGetIntegerv)
        {
            GLint numUuids = 0;
            gl.glGetError();
            gl.glGetIntegerv(GL_NUM_DEVICE_UUIDS_EXT, &numUuids);
            if (gl.glGetError() == GL_NO_ERROR && numUuids > 0 && numUuids <= 16)
            {
                gl.glGetUnsignedBytevEXT(GL_DRIVER_UUID_EXT, glDriverUuid.data());
                if (gl.glGetError() == GL_NO_ERROR)
                {
                    bool driverNonZero = false;
                    for (uint8_t b : glDriverUuid) if (b != 0) { driverNonZero = true; break; }
                    if (driverNonZero)
                    {
                        for (GLint i = 0; i < numUuids; ++i)
                        {
                            std::array<uint8_t, GL_UUID_SIZE_EXT> u{};
                            gl.glGetUnsignedBytei_vEXT(GL_DEVICE_UUID_EXT, static_cast<GLuint>(i), u.data());
                            if (gl.glGetError() == GL_NO_ERROR)
                            {
                                bool nonZero = false;
                                for (uint8_t b : u) if (b != 0) { nonZero = true; break; }
                                if (nonZero) glDeviceUuids.push_back(u);
                            }
                        }
                        hasGlUuids = !glDeviceUuids.empty();
                    }
                }
            }
        }

        mGlUuidMatched = false;
        VkPhysicalDevice chosen = VK_NULL_HANDLE;
        uint32_t chosenQueue = 0;

        for (VkPhysicalDevice pd : devs)
        {
            uint32_t qCount = 0;
            mVk->vkGetPhysicalDeviceQueueFamilyProperties(pd, &qCount, nullptr);
            std::vector<VkQueueFamilyProperties> qProps(qCount);
            mVk->vkGetPhysicalDeviceQueueFamilyProperties(pd, &qCount, qProps.data());

            uint32_t qIdx = UINT32_MAX;
            for (uint32_t i = 0; i < qCount; ++i)
            {
                VkBool32 present = VK_FALSE;
                mVk->vkGetPhysicalDeviceSurfaceSupportKHR(pd, i, mSurface, &present);
                if ((qProps[i].queueFlags & VK_QUEUE_GRAPHICS_BIT) && present)
                {
                    qIdx = i;
                    break;
                }
            }
            if (qIdx == UINT32_MAX)
                continue;

            if (chosen == VK_NULL_HANDLE)
            {
                chosen = pd;
                chosenQueue = qIdx;
            }

            if (hasGlUuids && mVk->vkGetPhysicalDeviceProperties2)
            {
                VkPhysicalDeviceIDProperties idProps{};
                idProps.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ID_PROPERTIES;
                VkPhysicalDeviceProperties2 props2{};
                props2.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2;
                props2.pNext = &idProps;
                mVk->vkGetPhysicalDeviceProperties2(pd, &props2);

                const bool driverMatches = (std::memcmp(idProps.driverUUID, glDriverUuid.data(), GL_UUID_SIZE_EXT) == 0);
                bool deviceMatches = false;
                for (const auto& u : glDeviceUuids)
                {
                    if (std::memcmp(idProps.deviceUUID, u.data(), GL_UUID_SIZE_EXT) == 0)
                    {
                        deviceMatches = true;
                        break;
                    }
                }
                if (driverMatches && deviceMatches)
                {
                    chosen = pd;
                    chosenQueue = qIdx;
                    mGlUuidMatched = true;
                    LogInfo("[Linux] Matched Vulkan GPU + driver UUID to OpenGL context: '%s'", props2.properties.deviceName);
                    break;
                }
            }
        }

        if (chosen == VK_NULL_HANDLE)
        {
            LogError("[Linux] No Vulkan GPU supports graphics + present on this surface.");
            return false;
        }

        mPhysDev = chosen;
        mQueueFamily = chosenQueue;
        mVk->vkGetPhysicalDeviceMemoryProperties(mPhysDev, &mMemProps);

        VkPhysicalDeviceProperties props{};
        mVk->vkGetPhysicalDeviceProperties(mPhysDev, &props);
        LogInfo("[Linux] Selected Vulkan GPU: '%s' (vendor=0x%04X, device=0x%04X, uuidMatch=%d)",
            props.deviceName, props.vendorID, props.deviceID, mGlUuidMatched ? 1 : 0);

        uint32_t extCount = 0;
        mVk->vkEnumerateDeviceExtensionProperties(mPhysDev, nullptr, &extCount, nullptr);
        std::vector<VkExtensionProperties> devExts(extCount);
        mVk->vkEnumerateDeviceExtensionProperties(mPhysDev, nullptr, &extCount, devExts.data());
        auto hasDevExt = [&](const char* name) {
            for (const auto& e : devExts)
                if (std::strcmp(e.extensionName, name) == 0)
                    return true;
            return false;
        };

        std::vector<const char*> enabledExts = { VK_KHR_SWAPCHAIN_EXTENSION_NAME };
        if (hasDevExt(VK_KHR_EXTERNAL_MEMORY_FD_EXTENSION_NAME))
            enabledExts.push_back(VK_KHR_EXTERNAL_MEMORY_FD_EXTENSION_NAME);
        if (hasDevExt(VK_KHR_EXTERNAL_SEMAPHORE_FD_EXTENSION_NAME))
            enabledExts.push_back(VK_KHR_EXTERNAL_SEMAPHORE_FD_EXTENSION_NAME);
        if (hasDevExt(VK_EXT_HDR_METADATA_EXTENSION_NAME))
            enabledExts.push_back(VK_EXT_HDR_METADATA_EXTENSION_NAME);

        float prio = 1.0f;
        VkDeviceQueueCreateInfo qci{};
        qci.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
        qci.queueFamilyIndex = mQueueFamily;
        qci.queueCount = 1;
        qci.pQueuePriorities = &prio;

        VkDeviceCreateInfo dci{};
        dci.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
        dci.queueCreateInfoCount = 1;
        dci.pQueueCreateInfos = &qci;
        dci.enabledExtensionCount = static_cast<uint32_t>(enabledExts.size());
        dci.ppEnabledExtensionNames = enabledExts.data();

        VkResult r = mVk->vkCreateDevice(mPhysDev, &dci, nullptr, &mDevice);
        if (r != VK_SUCCESS)
        {
            LogError("[Linux] vkCreateDevice failed (%d)", static_cast<int>(r));
            return false;
        }

        auto loadDev = [&](auto& dst, const char* name) {
            dst = reinterpret_cast<std::remove_reference_t<decltype(dst)>>(mVk->vkGetDeviceProcAddr(mDevice, name));
        };
        loadDev(mVk->vkDestroyDevice, "vkDestroyDevice");
        loadDev(mVk->vkGetDeviceQueue, "vkGetDeviceQueue");
        loadDev(mVk->vkDeviceWaitIdle, "vkDeviceWaitIdle");
        loadDev(mVk->vkQueueWaitIdle, "vkQueueWaitIdle");
        loadDev(mVk->vkCreateSwapchainKHR, "vkCreateSwapchainKHR");
        loadDev(mVk->vkDestroySwapchainKHR, "vkDestroySwapchainKHR");
        loadDev(mVk->vkGetSwapchainImagesKHR, "vkGetSwapchainImagesKHR");
        loadDev(mVk->vkAcquireNextImageKHR, "vkAcquireNextImageKHR");
        loadDev(mVk->vkQueuePresentKHR, "vkQueuePresentKHR");
        loadDev(mVk->vkGetMemoryFdKHR, "vkGetMemoryFdKHR");
        loadDev(mVk->vkGetSemaphoreFdKHR, "vkGetSemaphoreFdKHR");
        loadDev(mVk->vkSetHdrMetadataEXT, "vkSetHdrMetadataEXT");

        loadDev(mVk->vkCreateImage, "vkCreateImage");
        loadDev(mVk->vkDestroyImage, "vkDestroyImage");
        loadDev(mVk->vkGetImageMemoryRequirements, "vkGetImageMemoryRequirements");
        loadDev(mVk->vkBindImageMemory, "vkBindImageMemory");
        loadDev(mVk->vkCreateImageView, "vkCreateImageView");
        loadDev(mVk->vkDestroyImageView, "vkDestroyImageView");
        loadDev(mVk->vkCreateBuffer, "vkCreateBuffer");
        loadDev(mVk->vkDestroyBuffer, "vkDestroyBuffer");
        loadDev(mVk->vkGetBufferMemoryRequirements, "vkGetBufferMemoryRequirements");
        loadDev(mVk->vkBindBufferMemory, "vkBindBufferMemory");
        loadDev(mVk->vkAllocateMemory, "vkAllocateMemory");
        loadDev(mVk->vkFreeMemory, "vkFreeMemory");
        loadDev(mVk->vkMapMemory, "vkMapMemory");
        loadDev(mVk->vkUnmapMemory, "vkUnmapMemory");

        loadDev(mVk->vkCreateSampler, "vkCreateSampler");
        loadDev(mVk->vkDestroySampler, "vkDestroySampler");
        loadDev(mVk->vkCreateRenderPass, "vkCreateRenderPass");
        loadDev(mVk->vkDestroyRenderPass, "vkDestroyRenderPass");
        loadDev(mVk->vkCreateFramebuffer, "vkCreateFramebuffer");
        loadDev(mVk->vkDestroyFramebuffer, "vkDestroyFramebuffer");
        loadDev(mVk->vkCreateShaderModule, "vkCreateShaderModule");
        loadDev(mVk->vkDestroyShaderModule, "vkDestroyShaderModule");
        loadDev(mVk->vkCreateDescriptorSetLayout, "vkCreateDescriptorSetLayout");
        loadDev(mVk->vkDestroyDescriptorSetLayout, "vkDestroyDescriptorSetLayout");
        loadDev(mVk->vkCreatePipelineLayout, "vkCreatePipelineLayout");
        loadDev(mVk->vkDestroyPipelineLayout, "vkDestroyPipelineLayout");
        loadDev(mVk->vkCreateGraphicsPipelines, "vkCreateGraphicsPipelines");
        loadDev(mVk->vkDestroyPipeline, "vkDestroyPipeline");
        loadDev(mVk->vkCreateDescriptorPool, "vkCreateDescriptorPool");
        loadDev(mVk->vkDestroyDescriptorPool, "vkDestroyDescriptorPool");
        loadDev(mVk->vkAllocateDescriptorSets, "vkAllocateDescriptorSets");
        loadDev(mVk->vkUpdateDescriptorSets, "vkUpdateDescriptorSets");

        loadDev(mVk->vkCreateCommandPool, "vkCreateCommandPool");
        loadDev(mVk->vkDestroyCommandPool, "vkDestroyCommandPool");
        loadDev(mVk->vkAllocateCommandBuffers, "vkAllocateCommandBuffers");
        loadDev(mVk->vkResetCommandBuffer, "vkResetCommandBuffer");
        loadDev(mVk->vkBeginCommandBuffer, "vkBeginCommandBuffer");
        loadDev(mVk->vkEndCommandBuffer, "vkEndCommandBuffer");
        loadDev(mVk->vkCmdPipelineBarrier, "vkCmdPipelineBarrier");
        loadDev(mVk->vkCmdCopyBufferToImage, "vkCmdCopyBufferToImage");
        loadDev(mVk->vkCmdBeginRenderPass, "vkCmdBeginRenderPass");
        loadDev(mVk->vkCmdEndRenderPass, "vkCmdEndRenderPass");
        loadDev(mVk->vkCmdBindPipeline, "vkCmdBindPipeline");
        loadDev(mVk->vkCmdBindDescriptorSets, "vkCmdBindDescriptorSets");
        loadDev(mVk->vkCmdPushConstants, "vkCmdPushConstants");
        loadDev(mVk->vkCmdSetViewport, "vkCmdSetViewport");
        loadDev(mVk->vkCmdSetScissor, "vkCmdSetScissor");
        loadDev(mVk->vkCmdDraw, "vkCmdDraw");

        loadDev(mVk->vkCreateSemaphore, "vkCreateSemaphore");
        loadDev(mVk->vkDestroySemaphore, "vkDestroySemaphore");
        loadDev(mVk->vkCreateFence, "vkCreateFence");
        loadDev(mVk->vkDestroyFence, "vkDestroyFence");
        loadDev(mVk->vkWaitForFences, "vkWaitForFences");
        loadDev(mVk->vkResetFences, "vkResetFences");
        loadDev(mVk->vkQueueSubmit, "vkQueueSubmit");

        mVk->vkGetDeviceQueue(mDevice, mQueueFamily, 0, &mQueue);

        VkCommandPoolCreateInfo cpci{};
        cpci.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
        cpci.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
        cpci.queueFamilyIndex = mQueueFamily;
        if (mVk->vkCreateCommandPool(mDevice, &cpci, nullptr, &mCmdPool) != VK_SUCCESS)
            return false;

        VkCommandBufferAllocateInfo cbai{};
        cbai.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
        cbai.commandPool = mCmdPool;
        cbai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        cbai.commandBufferCount = 1;
        if (mVk->vkAllocateCommandBuffers(mDevice, &cbai, &mCmdBuf) != VK_SUCCESS)
            return false;

        VkSemaphoreCreateInfo semCi{};
        semCi.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
        if (mVk->vkCreateSemaphore(mDevice, &semCi, nullptr, &mImageAvailSem) != VK_SUCCESS)
            return false;

        return RecreateInFlightFenceSignaled();
    }

    bool VkHdrPresenter::RecreateInFlightFenceSignaled()
    {
        if (!mDevice || !mVk)
            return false;
        if (mInFlightFence != VK_NULL_HANDLE)
        {
            mVk->vkDestroyFence(mDevice, mInFlightFence, nullptr);
            mInFlightFence = VK_NULL_HANDLE;
        }
        VkFenceCreateInfo fenceCi{};
        fenceCi.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
        fenceCi.flags = VK_FENCE_CREATE_SIGNALED_BIT;
        return mVk->vkCreateFence(mDevice, &fenceCi, nullptr, &mInFlightFence) == VK_SUCCESS;
    }

    uint32_t VkHdrPresenter::FindMemoryType(uint32_t typeBits, VkMemoryPropertyFlags props) const
    {
        for (uint32_t i = 0; i < mMemProps.memoryTypeCount; ++i)
            if ((typeBits & (1u << i)) && (mMemProps.memoryTypes[i].propertyFlags & props) == props)
                return i;
        return UINT32_MAX;
    }

    void VkHdrPresenter::DestroySwapchain()
    {
        mSwapchainValid = false;
        if (!mDevice || !mVk)
            return;
        mVk->vkDeviceWaitIdle(mDevice);
        for (auto sem : mRenderDoneSems)
            mVk->vkDestroySemaphore(mDevice, sem, nullptr);
        mRenderDoneSems.clear();
        for (auto fb : mSwapFramebuffers)
            mVk->vkDestroyFramebuffer(mDevice, fb, nullptr);
        mSwapFramebuffers.clear();
        for (auto iv : mSwapViews)
            mVk->vkDestroyImageView(mDevice, iv, nullptr);
        mSwapViews.clear();
        mSwapImages.clear();
        if (mPipeline) { mVk->vkDestroyPipeline(mDevice, mPipeline, nullptr); mPipeline = VK_NULL_HANDLE; }
        if (mRenderPass) { mVk->vkDestroyRenderPass(mDevice, mRenderPass, nullptr); mRenderPass = VK_NULL_HANDLE; }
        if (mSwapchain) { mVk->vkDestroySwapchainKHR(mDevice, mSwapchain, nullptr); mSwapchain = VK_NULL_HANDLE; }
    }

    bool VkHdrPresenter::CreateSwapchainAndRenderPass(int width, int height, int swapInterval, const Config& cfg)
    {
        DestroySwapchain();

        VkSurfaceCapabilitiesKHR caps{};
        if (mVk->vkGetPhysicalDeviceSurfaceCapabilitiesKHR(mPhysDev, mSurface, &caps) != VK_SUCCESS)
            return false;

        mSwapExtent.width = (caps.currentExtent.width != UINT32_MAX)
            ? caps.currentExtent.width
            : std::clamp(static_cast<uint32_t>(std::max(width, 0)), caps.minImageExtent.width, caps.maxImageExtent.width);
        mSwapExtent.height = (caps.currentExtent.height != UINT32_MAX)
            ? caps.currentExtent.height
            : std::clamp(static_cast<uint32_t>(std::max(height, 0)), caps.minImageExtent.height, caps.maxImageExtent.height);

        if (mSwapExtent.width == 0 || mSwapExtent.height == 0)
            return false;

        uint32_t fmtCount = 0;
        mVk->vkGetPhysicalDeviceSurfaceFormatsKHR(mPhysDev, mSurface, &fmtCount, nullptr);
        if (fmtCount == 0)
            return false;
        std::vector<VkSurfaceFormatKHR> fmts(fmtCount);
        mVk->vkGetPhysicalDeviceSurfaceFormatsKHR(mPhysDev, mSurface, &fmtCount, fmts.data());

        auto findFmt = [&](VkFormat f, VkColorSpaceKHR cs) -> bool {
            for (const auto& sf : fmts)
                if (sf.format == f && sf.colorSpace == cs)
                    return true;
            return false;
        };

        VkSurfaceFormatKHR chosen = fmts[0];
        mOutMode = 2; // SDR default if no HDR surface format is advertised

        const bool wantScRgbFirst = (cfg.outputMode == OutputMode::ScRGB);
        if (wantScRgbFirst && findFmt(VK_FORMAT_R16G16B16A16_SFLOAT, VK_COLOR_SPACE_EXTENDED_SRGB_LINEAR_EXT))
        {
            chosen = { VK_FORMAT_R16G16B16A16_SFLOAT, VK_COLOR_SPACE_EXTENDED_SRGB_LINEAR_EXT };
            mOutMode = 0;
        }
        else if (findFmt(VK_FORMAT_A2B10G10R10_UNORM_PACK32, VK_COLOR_SPACE_HDR10_ST2084_EXT))
        {
            chosen = { VK_FORMAT_A2B10G10R10_UNORM_PACK32, VK_COLOR_SPACE_HDR10_ST2084_EXT };
            mOutMode = 1;
        }
        else if (findFmt(VK_FORMAT_A2R10G10B10_UNORM_PACK32, VK_COLOR_SPACE_HDR10_ST2084_EXT))
        {
            chosen = { VK_FORMAT_A2R10G10B10_UNORM_PACK32, VK_COLOR_SPACE_HDR10_ST2084_EXT };
            mOutMode = 1;
        }
        else if (findFmt(VK_FORMAT_R16G16B16A16_SFLOAT, VK_COLOR_SPACE_HDR10_ST2084_EXT))
        {
            chosen = { VK_FORMAT_R16G16B16A16_SFLOAT, VK_COLOR_SPACE_HDR10_ST2084_EXT };
            mOutMode = 1;
        }
        else if (findFmt(VK_FORMAT_R16G16B16A16_SFLOAT, VK_COLOR_SPACE_EXTENDED_SRGB_LINEAR_EXT))
        {
            chosen = { VK_FORMAT_R16G16B16A16_SFLOAT, VK_COLOR_SPACE_EXTENDED_SRGB_LINEAR_EXT };
            mOutMode = 0;
        }
        else
        {
            for (const auto& sf : fmts)
            {
                if (sf.colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR &&
                    (sf.format == VK_FORMAT_B8G8R8A8_UNORM || sf.format == VK_FORMAT_R8G8B8A8_UNORM))
                {
                    chosen = sf;
                    break;
                }
            }
            LogWarn("[Linux] Compositor did not advertise an HDR surface format (found %u formats). Falling back to SDR. "
                    "Make sure you launched with Gamescope --hdr-enabled or Wayland HDR.", fmtCount);
        }

        mSwapFormat = chosen.format;
        mSwapColorSpace = chosen.colorSpace;

        uint32_t imgCount = std::max(caps.minImageCount + 1, 3u);
        if (caps.maxImageCount > 0 && imgCount > caps.maxImageCount)
            imgCount = caps.maxImageCount;

        uint32_t pmCount = 0;
        mVk->vkGetPhysicalDeviceSurfacePresentModesKHR(mPhysDev, mSurface, &pmCount, nullptr);
        std::vector<VkPresentModeKHR> pms(pmCount);
        mVk->vkGetPhysicalDeviceSurfacePresentModesKHR(mPhysDev, mSurface, &pmCount, pms.data());
        auto hasPm = [&](VkPresentModeKHR targetPm) {
            for (auto pm : pms) if (pm == targetPm) return true;
            return false;
        };

        VkPresentModeKHR presentMode = VK_PRESENT_MODE_FIFO_KHR;
        if (swapInterval == 0)
        {
            if (cfg.allowTearing && hasPm(VK_PRESENT_MODE_IMMEDIATE_KHR))
                presentMode = VK_PRESENT_MODE_IMMEDIATE_KHR;
            else if (hasPm(VK_PRESENT_MODE_MAILBOX_KHR))
                presentMode = VK_PRESENT_MODE_MAILBOX_KHR;
        }

        VkSwapchainCreateInfoKHR sci{};
        sci.sType = VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR;
        sci.surface = mSurface;
        sci.minImageCount = imgCount;
        sci.imageFormat = mSwapFormat;
        sci.imageColorSpace = mSwapColorSpace;
        sci.imageExtent = mSwapExtent;
        sci.imageArrayLayers = 1;
        sci.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
        sci.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
        sci.preTransform = caps.currentTransform;
        sci.compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
        sci.presentMode = presentMode;
        sci.clipped = VK_TRUE;

        VkResult r = mVk->vkCreateSwapchainKHR(mDevice, &sci, nullptr, &mSwapchain);
        if (r != VK_SUCCESS)
        {
            LogError("[Linux] vkCreateSwapchainKHR failed (%d)", static_cast<int>(r));
            return false;
        }

        if (mOutMode == 1 && mVk->vkSetHdrMetadataEXT)
        {
            VkHdrMetadataEXT md{};
            md.sType = VK_STRUCTURE_TYPE_HDR_METADATA_EXT;
            md.displayPrimaryRed   = { 0.708f, 0.292f };
            md.displayPrimaryGreen = { 0.170f, 0.797f };
            md.displayPrimaryBlue  = { 0.131f, 0.046f };
            md.whitePoint          = { 0.3127f, 0.3290f };
            md.maxLuminance = cfg.hdrMaxLuminanceNits;
            md.minLuminance = 0.0001f;
            md.maxContentLightLevel = cfg.hdrMaxLuminanceNits;
            // Frame-average light level is not measured; 0 is CTA-861.3's "unknown".
            md.maxFrameAverageLightLevel = 0.0f;
            mVk->vkSetHdrMetadataEXT(mDevice, 1, &mSwapchain, &md);
        }

        uint32_t scImgCount = 0;
        mVk->vkGetSwapchainImagesKHR(mDevice, mSwapchain, &scImgCount, nullptr);
        mSwapImages.resize(scImgCount);
        mVk->vkGetSwapchainImagesKHR(mDevice, mSwapchain, &scImgCount, mSwapImages.data());

        VkAttachmentDescription att{};
        att.format = mSwapFormat;
        att.samples = VK_SAMPLE_COUNT_1_BIT;
        att.loadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        att.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        att.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        att.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        att.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        att.finalLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;

        VkAttachmentReference colorRef{ 0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL };
        VkSubpassDescription sub{};
        sub.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
        sub.colorAttachmentCount = 1;
        sub.pColorAttachments = &colorRef;

        VkSubpassDependency dep{};
        dep.srcSubpass = VK_SUBPASS_EXTERNAL;
        dep.dstSubpass = 0;
        dep.srcStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
        dep.dstStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
        dep.srcAccessMask = 0;
        dep.dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;

        VkRenderPassCreateInfo rpci{};
        rpci.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
        rpci.attachmentCount = 1;
        rpci.pAttachments = &att;
        rpci.subpassCount = 1;
        rpci.pSubpasses = &sub;
        rpci.dependencyCount = 1;
        rpci.pDependencies = &dep;
        if (mVk->vkCreateRenderPass(mDevice, &rpci, nullptr, &mRenderPass) != VK_SUCCESS)
            return false;

        mSwapViews.resize(scImgCount);
        mSwapFramebuffers.resize(scImgCount);
        mRenderDoneSems.resize(scImgCount, VK_NULL_HANDLE);
        VkSemaphoreCreateInfo semCi{};
        semCi.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;

        for (uint32_t i = 0; i < scImgCount; ++i)
        {
            VkImageViewCreateInfo ivci{};
            ivci.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
            ivci.image = mSwapImages[i];
            ivci.viewType = VK_IMAGE_VIEW_TYPE_2D;
            ivci.format = mSwapFormat;
            ivci.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
            if (mVk->vkCreateImageView(mDevice, &ivci, nullptr, &mSwapViews[i]) != VK_SUCCESS)
                return false;

            VkFramebufferCreateInfo fbci{};
            fbci.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
            fbci.renderPass = mRenderPass;
            fbci.attachmentCount = 1;
            fbci.pAttachments = &mSwapViews[i];
            fbci.width = mSwapExtent.width;
            fbci.height = mSwapExtent.height;
            fbci.layers = 1;
            if (mVk->vkCreateFramebuffer(mDevice, &fbci, nullptr, &mSwapFramebuffers[i]) != VK_SUCCESS)
                return false;

            if (mVk->vkCreateSemaphore(mDevice, &semCi, nullptr, &mRenderDoneSems[i]) != VK_SUCCESS)
                return false;
        }

        mSwapInterval = swapInterval;
        LogInfo("[Linux] Created Vulkan swapchain (%ux%u, fmt=%d, colorSpace=%s, present=%s)",
            mSwapExtent.width, mSwapExtent.height, static_cast<int>(mSwapFormat),
            ColorSpaceName(mSwapColorSpace), PresentModeName(presentMode));
        return CreatePipeline();
    }

    bool VkHdrPresenter::CreatePipeline()
    {
        if (!mSampler)
        {
            VkSamplerCreateInfo sci{};
            sci.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
            sci.magFilter = VK_FILTER_LINEAR;
            sci.minFilter = VK_FILTER_LINEAR;
            sci.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
            sci.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
            sci.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
            if (mVk->vkCreateSampler(mDevice, &sci, nullptr, &mSampler) != VK_SUCCESS)
                return false;
        }

        if (!mDescLayout)
        {
            VkDescriptorSetLayoutBinding b[2]{};
            b[0] = { 0, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr };
            b[1] = { 1, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr };
            VkDescriptorSetLayoutCreateInfo dci{};
            dci.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
            dci.bindingCount = 2;
            dci.pBindings = b;
            if (mVk->vkCreateDescriptorSetLayout(mDevice, &dci, nullptr, &mDescLayout) != VK_SUCCESS)
                return false;
        }

        if (!mDescPool)
        {
            VkDescriptorPoolSize ps{ VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 2 };
            VkDescriptorPoolCreateInfo dpci{};
            dpci.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
            dpci.maxSets = 1;
            dpci.poolSizeCount = 1;
            dpci.pPoolSizes = &ps;
            if (mVk->vkCreateDescriptorPool(mDevice, &dpci, nullptr, &mDescPool) != VK_SUCCESS)
                return false;

            VkDescriptorSetAllocateInfo dsai{};
            dsai.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
            dsai.descriptorPool = mDescPool;
            dsai.descriptorSetCount = 1;
            dsai.pSetLayouts = &mDescLayout;
            if (mVk->vkAllocateDescriptorSets(mDevice, &dsai, &mDescSet) != VK_SUCCESS)
                return false;
        }

        if (!mPipeLayout)
        {
            VkPushConstantRange pcr{ VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(PushConstants) };
            VkPipelineLayoutCreateInfo plci{};
            plci.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
            plci.setLayoutCount = 1;
            plci.pSetLayouts = &mDescLayout;
            plci.pushConstantRangeCount = 1;
            plci.pPushConstantRanges = &pcr;
            if (mVk->vkCreatePipelineLayout(mDevice, &plci, nullptr, &mPipeLayout) != VK_SUCCESS)
                return false;
        }

        VkShaderModule vs = VK_NULL_HANDLE, fs = VK_NULL_HANDLE;
        VkShaderModuleCreateInfo vsci{};
        vsci.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
        vsci.codeSize = sizeof(kCompositeVertSpv);
        vsci.pCode = kCompositeVertSpv;
        VkShaderModuleCreateInfo fsci{};
        fsci.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
        fsci.codeSize = sizeof(kCompositeFragSpv);
        fsci.pCode = kCompositeFragSpv;
        if (mVk->vkCreateShaderModule(mDevice, &vsci, nullptr, &vs) != VK_SUCCESS ||
            mVk->vkCreateShaderModule(mDevice, &fsci, nullptr, &fs) != VK_SUCCESS)
        {
            if (vs) mVk->vkDestroyShaderModule(mDevice, vs, nullptr);
            if (fs) mVk->vkDestroyShaderModule(mDevice, fs, nullptr);
            return false;
        }

        VkPipelineShaderStageCreateInfo stages[2]{};
        stages[0].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
        stages[0].module = vs;
        stages[0].pName = "main";
        stages[1].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
        stages[1].module = fs;
        stages[1].pName = "main";

        VkPipelineVertexInputStateCreateInfo vi{};
        vi.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
        VkPipelineInputAssemblyStateCreateInfo ia{};
        ia.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
        ia.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
        VkPipelineViewportStateCreateInfo vp{};
        vp.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
        vp.viewportCount = 1;
        vp.scissorCount = 1;
        VkPipelineRasterizationStateCreateInfo rs{};
        rs.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
        rs.polygonMode = VK_POLYGON_MODE_FILL;
        rs.cullMode = VK_CULL_MODE_NONE;
        rs.lineWidth = 1.0f;
        VkPipelineMultisampleStateCreateInfo ms{};
        ms.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
        ms.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
        VkPipelineColorBlendAttachmentState cba{};
        cba.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
        VkPipelineColorBlendStateCreateInfo cb{};
        cb.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
        cb.attachmentCount = 1;
        cb.pAttachments = &cba;
        VkDynamicState dynStates[2] = { VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR };
        VkPipelineDynamicStateCreateInfo dyn{};
        dyn.sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO;
        dyn.dynamicStateCount = 2;
        dyn.pDynamicStates = dynStates;

        VkGraphicsPipelineCreateInfo gpci{};
        gpci.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
        gpci.stageCount = 2;
        gpci.pStages = stages;
        gpci.pVertexInputState = &vi;
        gpci.pInputAssemblyState = &ia;
        gpci.pViewportState = &vp;
        gpci.pRasterizationState = &rs;
        gpci.pMultisampleState = &ms;
        gpci.pColorBlendState = &cb;
        gpci.pDynamicState = &dyn;
        gpci.layout = mPipeLayout;
        gpci.renderPass = mRenderPass;

        VkResult r = mVk->vkCreateGraphicsPipelines(mDevice, VK_NULL_HANDLE, 1, &gpci, nullptr, &mPipeline);
        mVk->vkDestroyShaderModule(mDevice, vs, nullptr);
        mVk->vkDestroyShaderModule(mDevice, fs, nullptr);
        return r == VK_SUCCESS;
    }

    bool VkHdrPresenter::CreateSharedImage(
        int w, int h, VkFormat vkFmt, GLenum glInternalFmt, bool externalFd, SharedImage& out, const GlInteropProcs& gl)
    {
        const VkImageUsageFlags usage = externalFd
            ? (VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT |
               VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT)
            : (VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT);

        if (externalFd && mVk->vkGetPhysicalDeviceImageFormatProperties2)
        {
            VkPhysicalDeviceExternalImageFormatInfo extFmtInfo{};
            extFmtInfo.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_EXTERNAL_IMAGE_FORMAT_INFO;
            extFmtInfo.handleType = VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_FD_BIT;

            VkPhysicalDeviceImageFormatInfo2 fmtInfo{};
            fmtInfo.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_IMAGE_FORMAT_INFO_2;
            fmtInfo.pNext = &extFmtInfo;
            fmtInfo.format = vkFmt;
            fmtInfo.type = VK_IMAGE_TYPE_2D;
            fmtInfo.tiling = VK_IMAGE_TILING_OPTIMAL;
            fmtInfo.usage = usage;

            VkExternalImageFormatProperties extProps{};
            extProps.sType = VK_STRUCTURE_TYPE_EXTERNAL_IMAGE_FORMAT_PROPERTIES;
            VkImageFormatProperties2 props2{};
            props2.sType = VK_STRUCTURE_TYPE_IMAGE_FORMAT_PROPERTIES_2;
            props2.pNext = &extProps;

            if (mVk->vkGetPhysicalDeviceImageFormatProperties2(mPhysDev, &fmtInfo, &props2) != VK_SUCCESS ||
                !(extProps.externalMemoryProperties.externalMemoryFeatures & VK_EXTERNAL_MEMORY_FEATURE_EXPORTABLE_BIT))
            {
                return false;
            }
        }

        VkExternalMemoryImageCreateInfo extInfo{};
        extInfo.sType = VK_STRUCTURE_TYPE_EXTERNAL_MEMORY_IMAGE_CREATE_INFO;
        extInfo.handleTypes = VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_FD_BIT;

        VkImageCreateInfo ici{};
        ici.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
        ici.pNext = externalFd ? &extInfo : nullptr;
        ici.imageType = VK_IMAGE_TYPE_2D;
        ici.format = vkFmt;
        ici.extent = { static_cast<uint32_t>(w), static_cast<uint32_t>(h), 1 };
        ici.mipLevels = 1;
        ici.arrayLayers = 1;
        ici.samples = VK_SAMPLE_COUNT_1_BIT;
        ici.tiling = VK_IMAGE_TILING_OPTIMAL;
        ici.usage = usage;
        ici.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
        ici.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        if (mVk->vkCreateImage(mDevice, &ici, nullptr, &out.image) != VK_SUCCESS)
            return false;

        VkMemoryRequirements mr{};
        mVk->vkGetImageMemoryRequirements(mDevice, out.image, &mr);
        out.memSize = mr.size;
        uint32_t memType = FindMemoryType(mr.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
        if (memType == UINT32_MAX)
            return false;

        VkMemoryDedicatedAllocateInfo ded{};
        ded.sType = VK_STRUCTURE_TYPE_MEMORY_DEDICATED_ALLOCATE_INFO;
        ded.image = out.image;

        VkExportMemoryAllocateInfo exp{};
        exp.sType = VK_STRUCTURE_TYPE_EXPORT_MEMORY_ALLOCATE_INFO;
        exp.pNext = &ded;
        exp.handleTypes = VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_FD_BIT;

        VkMemoryAllocateInfo mai{};
        mai.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
        mai.pNext = externalFd ? static_cast<void*>(&exp) : static_cast<void*>(&ded);
        mai.allocationSize = mr.size;
        mai.memoryTypeIndex = memType;
        if (mVk->vkAllocateMemory(mDevice, &mai, nullptr, &out.memory) != VK_SUCCESS)
            return false;
        if (mVk->vkBindImageMemory(mDevice, out.image, out.memory, 0) != VK_SUCCESS)
            return false;

        VkImageViewCreateInfo ivci{};
        ivci.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
        ivci.image = out.image;
        ivci.viewType = VK_IMAGE_VIEW_TYPE_2D;
        ivci.format = vkFmt;
        ivci.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
        if (mVk->vkCreateImageView(mDevice, &ivci, nullptr, &out.view) != VK_SUCCESS)
            return false;

        if (!externalFd)
            return true;

        VkMemoryGetFdInfoKHR fdInfo{};
        fdInfo.sType = VK_STRUCTURE_TYPE_MEMORY_GET_FD_INFO_KHR;
        fdInfo.memory = out.memory;
        fdInfo.handleType = VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_FD_BIT;
        int fd = -1;
        if (!mVk->vkGetMemoryFdKHR || mVk->vkGetMemoryFdKHR(mDevice, &fdInfo, &fd) != VK_SUCCESS || fd < 0)
            return false;

        GLint prevTex = 0;
        if (gl.glGetIntegerv)
            gl.glGetIntegerv(GL_TEXTURE_BINDING_2D, &prevTex);

        gl.glGetError();
        gl.glCreateMemoryObjectsEXT(1, &out.glMemObj);
        if (out.glMemObj == 0 || gl.glGetError() != GL_NO_ERROR)
        {
            close(fd);
            return false;
        }
        const GLint dedicated = GL_TRUE;
        if (gl.glMemoryObjectParameterivEXT)
            gl.glMemoryObjectParameterivEXT(out.glMemObj, GL_DEDICATED_MEMORY_OBJECT_EXT, &dedicated);
        gl.glImportMemoryFdEXT(out.glMemObj, static_cast<uint64_t>(out.memSize), GL_HANDLE_TYPE_OPAQUE_FD_EXT, fd);
        if (gl.glGetError() != GL_NO_ERROR)
        {
            close(fd);
            return false;
        }
        // GL now owns fd on success.
        gl.glGenTextures(1, &out.glTex);
        gl.glBindTexture(GL_TEXTURE_2D, out.glTex);
        const GLint tiling = GL_OPTIMAL_TILING_EXT;
        gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_TILING_EXT, tiling);
        gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        gl.glTexStorageMem2DEXT(GL_TEXTURE_2D, 1, glInternalFmt, w, h, out.glMemObj, 0);
        const GLenum texErr = gl.glGetError();
        gl.glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(prevTex));
        if (texErr != GL_NO_ERROR || out.glTex == 0)
            return false;

        gl.glGenFramebuffers(1, &out.glFbo);
        gl.glBindFramebuffer(GL_DRAW_FRAMEBUFFER, out.glFbo);
        gl.glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, out.glTex, 0);
        const bool fboComplete = (!gl.glCheckFramebufferStatus ||
            gl.glCheckFramebufferStatus(GL_DRAW_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE);
        return fboComplete && gl.glGetError() == GL_NO_ERROR;
    }

    bool VkHdrPresenter::TransitionExternalImagesInitialLayout()
    {
        if (!mCmdBuf || !mDevice || !mVk)
            return false;

        mVk->vkWaitForFences(mDevice, 1, &mInFlightFence, VK_TRUE, kWaitTimeoutNs);
        mVk->vkResetCommandBuffer(mCmdBuf, 0);
        VkCommandBufferBeginInfo bi{
            VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO, nullptr, VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT, nullptr
        };
        if (mVk->vkBeginCommandBuffer(mCmdBuf, &bi) != VK_SUCCESS)
            return false;

        VkImageMemoryBarrier bs[2]{};
        for (int i = 0; i < 2; ++i)
        {
            bs[i].sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
            bs[i].oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
            bs[i].newLayout = VK_IMAGE_LAYOUT_GENERAL;
            bs[i].srcQueueFamilyIndex = mQueueFamily;
            bs[i].dstQueueFamilyIndex = VK_QUEUE_FAMILY_EXTERNAL;
            bs[i].image = (i == 0) ? mSceneImg.image : mUiImg.image;
            bs[i].subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
            bs[i].srcAccessMask = 0;
            bs[i].dstAccessMask = 0;
        }
        mVk->vkCmdPipelineBarrier(
            mCmdBuf,
            VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
            VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT,
            0, 0, nullptr, 0, nullptr, 2, bs);

        if (mVk->vkEndCommandBuffer(mCmdBuf) != VK_SUCCESS)
            return false;

        VkSubmitInfo si{};
        si.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
        si.commandBufferCount = 1;
        si.pCommandBuffers = &mCmdBuf;
        if (mVk->vkQueueSubmit(mQueue, 1, &si, VK_NULL_HANDLE) != VK_SUCCESS)
            return false;
        mVk->vkQueueWaitIdle(mQueue);
        return true;
    }

    bool VkHdrPresenter::TransitionPboImagesInitialLayout()
    {
        if (!mCmdBuf || !mDevice || !mVk)
            return false;

        mVk->vkWaitForFences(mDevice, 1, &mInFlightFence, VK_TRUE, kWaitTimeoutNs);
        mVk->vkResetCommandBuffer(mCmdBuf, 0);
        VkCommandBufferBeginInfo bi{
            VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO, nullptr, VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT, nullptr
        };
        if (mVk->vkBeginCommandBuffer(mCmdBuf, &bi) != VK_SUCCESS)
            return false;

        // Zero staging buffers and upload once so both scene and UI images start cleanly in SHADER_READ_ONLY_OPTIMAL.
        std::memset(mSceneStageMapped, 0, static_cast<size_t>(mWidth) * mHeight * 8);
        std::memset(mUiStageMapped, 0, static_cast<size_t>(mWidth) * mHeight * 4);

        auto initCopy = [&](VkBuffer buf, VkImage img) {
            VkImageMemoryBarrier b1{};
            b1.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
            b1.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
            b1.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
            b1.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            b1.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            b1.image = img;
            b1.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
            b1.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
            mVk->vkCmdPipelineBarrier(mCmdBuf, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1, &b1);

            VkBufferImageCopy reg{};
            reg.imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
            reg.imageExtent = { static_cast<uint32_t>(mWidth), static_cast<uint32_t>(mHeight), 1 };
            mVk->vkCmdCopyBufferToImage(mCmdBuf, buf, img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &reg);

            VkImageMemoryBarrier b2 = b1;
            b2.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
            b2.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
            b2.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
            b2.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
            mVk->vkCmdPipelineBarrier(mCmdBuf, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, 0, 0, nullptr, 0, nullptr, 1, &b2);
        };
        initCopy(mSceneStageBuf, mSceneImg.image);
        initCopy(mUiStageBuf, mUiImg.image);

        if (mVk->vkEndCommandBuffer(mCmdBuf) != VK_SUCCESS)
            return false;

        VkSubmitInfo si{};
        si.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
        si.commandBufferCount = 1;
        si.pCommandBuffers = &mCmdBuf;
        if (mVk->vkQueueSubmit(mQueue, 1, &si, VK_NULL_HANDLE) != VK_SUCCESS)
            return false;
        mVk->vkQueueWaitIdle(mQueue);
        return true;
    }

    void VkHdrPresenter::DestroySharedImage(SharedImage& img, const GlInteropProcs* gl)
    {
        if (gl)
        {
            if (img.glFbo && gl->glDeleteFramebuffers) gl->glDeleteFramebuffers(1, &img.glFbo);
            if (img.glTex && gl->glDeleteTextures) gl->glDeleteTextures(1, &img.glTex);
            if (img.glMemObj && gl->glDeleteMemoryObjectsEXT) gl->glDeleteMemoryObjectsEXT(1, &img.glMemObj);
        }
        if (mDevice && mVk)
        {
            if (img.view) mVk->vkDestroyImageView(mDevice, img.view, nullptr);
            if (img.image) mVk->vkDestroyImage(mDevice, img.image, nullptr);
            if (img.memory) mVk->vkFreeMemory(mDevice, img.memory, nullptr);
        }
        img = {};
    }

    void VkHdrPresenter::DestroyTransferResources(const GlInteropProcs* gl)
    {
        if (mDevice && mVk)
            mVk->vkDeviceWaitIdle(mDevice);

        DestroySharedImage(mSceneImg, gl);
        DestroySharedImage(mUiImg, gl);

        if (gl)
        {
            if (mGlSignalSem && gl->glDeleteSemaphoresEXT) gl->glDeleteSemaphoresEXT(1, &mGlSignalSem);
            if (mScenePbo[0] && gl->glDeleteBuffers) gl->glDeleteBuffers(2, mScenePbo);
            if (mUiPbo[0] && gl->glDeleteBuffers) gl->glDeleteBuffers(2, mUiPbo);
        }
        mGlSignalSem = 0;
        mScenePbo[0] = mScenePbo[1] = 0;
        mUiPbo[0] = mUiPbo[1] = 0;
        mPboIdx = 0;
        mPboPrimed = false;
        mPboPrevSceneIsLinearHdr = false;
        mPboPrevHasUiOverlay = false;

        if (mDevice && mVk)
        {
            if (mGlToVkSem) { mVk->vkDestroySemaphore(mDevice, mGlToVkSem, nullptr); mGlToVkSem = VK_NULL_HANDLE; }
            if (mSceneStageMapped && mSceneStageMem) mVk->vkUnmapMemory(mDevice, mSceneStageMem);
            if (mUiStageMapped && mUiStageMem) mVk->vkUnmapMemory(mDevice, mUiStageMem);
            if (mSceneStageBuf) mVk->vkDestroyBuffer(mDevice, mSceneStageBuf, nullptr);
            if (mSceneStageMem) mVk->vkFreeMemory(mDevice, mSceneStageMem, nullptr);
            if (mUiStageBuf) mVk->vkDestroyBuffer(mDevice, mUiStageBuf, nullptr);
            if (mUiStageMem) mVk->vkFreeMemory(mDevice, mUiStageMem, nullptr);
        }
        mSceneStageMapped = mUiStageMapped = nullptr;
        mSceneStageBuf = mUiStageBuf = VK_NULL_HANDLE;
        mSceneStageMem = mUiStageMem = VK_NULL_HANDLE;
        mUseExtSem = false;
        mBackend = VkTransferBackend::Unset;
    }

    bool VkHdrPresenter::CreateTransferResources(int width, int height, const GlInteropProcs& gl, const Config& cfg)
    {
        DestroyTransferResources(&gl);

        GLint prevDraw = 0;
        if (gl.glGetIntegerv)
            gl.glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &prevDraw);

        const bool glHasMemExt =
            HasGlExtension(gl, "GL_EXT_memory_object") &&
            HasGlExtension(gl, "GL_EXT_memory_object_fd");
        const bool glHasSemExt =
            HasGlExtension(gl, "GL_EXT_semaphore") &&
            HasGlExtension(gl, "GL_EXT_semaphore_fd");

        const bool canExtFd =
            cfg.transferMode != TransferMode::Pbo &&
            mGlUuidMatched &&
            glHasMemExt &&
            mVk->vkGetMemoryFdKHR != nullptr &&
            gl.glCreateMemoryObjectsEXT != nullptr &&
            gl.glImportMemoryFdEXT != nullptr &&
            gl.glTexStorageMem2DEXT != nullptr;

        if (canExtFd)
        {
            if (CreateSharedImage(width, height, VK_FORMAT_R16G16B16A16_SFLOAT, GL_RGBA16F, true, mSceneImg, gl) &&
                CreateSharedImage(width, height, VK_FORMAT_R8G8B8A8_UNORM, GL_RGBA8, true, mUiImg, gl) &&
                TransitionExternalImagesInitialLayout())
            {
                mBackend = VkTransferBackend::ExtMemoryFd;

                if (glHasSemExt && mVk->vkGetSemaphoreFdKHR &&
                    gl.glGenSemaphoresEXT && gl.glImportSemaphoreFdEXT && gl.glSignalSemaphoreEXT)
                {
                    VkExportSemaphoreCreateInfo esci{};
                    esci.sType = VK_STRUCTURE_TYPE_EXPORT_SEMAPHORE_CREATE_INFO;
                    esci.handleTypes = VK_EXTERNAL_SEMAPHORE_HANDLE_TYPE_OPAQUE_FD_BIT;
                    VkSemaphoreCreateInfo sci{};
                    sci.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
                    sci.pNext = &esci;
                    if (mVk->vkCreateSemaphore(mDevice, &sci, nullptr, &mGlToVkSem) == VK_SUCCESS)
                    {
                        VkSemaphoreGetFdInfoKHR sfi{};
                        sfi.sType = VK_STRUCTURE_TYPE_SEMAPHORE_GET_FD_INFO_KHR;
                        sfi.semaphore = mGlToVkSem;
                        sfi.handleType = VK_EXTERNAL_SEMAPHORE_HANDLE_TYPE_OPAQUE_FD_BIT;
                        int semFd = -1;
                        if (mVk->vkGetSemaphoreFdKHR(mDevice, &sfi, &semFd) == VK_SUCCESS && semFd >= 0)
                        {
                            gl.glGetError();
                            gl.glGenSemaphoresEXT(1, &mGlSignalSem);
                            if (mGlSignalSem != 0)
                            {
                                gl.glImportSemaphoreFdEXT(mGlSignalSem, GL_HANDLE_TYPE_OPAQUE_FD_EXT, semFd);
                                if (gl.glGetError() == GL_NO_ERROR)
                                    mUseExtSem = true;
                                else
                                    close(semFd);
                            }
                            else
                            {
                                close(semFd);
                            }
                        }
                    }
                }
            }
            else
            {
                LogWarn("[Linux] GL_EXT_memory_object_fd init failed; falling back to PBO staging.");
                DestroyTransferResources(&gl);
            }
        }
        else if (cfg.transferMode != TransferMode::Pbo)
        {
            LogInfo("[Linux] Skipping FD interop (uuidMatch=%d, glMemExt=%d); using PBO staging.",
                mGlUuidMatched ? 1 : 0, glHasMemExt ? 1 : 0);
        }

        if (mBackend == VkTransferBackend::Unset)
        {
            if (!CreateSharedImage(width, height, VK_FORMAT_R16G16B16A16_SFLOAT, GL_RGBA16F, false, mSceneImg, gl) ||
                !CreateSharedImage(width, height, VK_FORMAT_R8G8B8A8_UNORM, GL_RGBA8, false, mUiImg, gl))
            {
                if (gl.glBindFramebuffer) gl.glBindFramebuffer(GL_DRAW_FRAMEBUFFER, static_cast<GLuint>(prevDraw));
                return false;
            }

            auto makeStaging = [&](VkDeviceSize bytes, VkBuffer& buf, VkDeviceMemory& mem, void*& mapped) -> bool {
                VkBufferCreateInfo bci{};
                bci.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
                bci.size = bytes;
                bci.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
                bci.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
                if (mVk->vkCreateBuffer(mDevice, &bci, nullptr, &buf) != VK_SUCCESS)
                    return false;
                VkMemoryRequirements mr{};
                mVk->vkGetBufferMemoryRequirements(mDevice, buf, &mr);
                uint32_t mt = FindMemoryType(mr.memoryTypeBits,
                    VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
                if (mt == UINT32_MAX)
                    return false;
                VkMemoryAllocateInfo mai{ VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, nullptr, mr.size, mt };
                if (mVk->vkAllocateMemory(mDevice, &mai, nullptr, &mem) != VK_SUCCESS)
                    return false;
                if (mVk->vkBindBufferMemory(mDevice, buf, mem, 0) != VK_SUCCESS)
                    return false;
                return mVk->vkMapMemory(mDevice, mem, 0, bytes, 0, &mapped) == VK_SUCCESS;
            };

            const VkDeviceSize sceneBytes = static_cast<VkDeviceSize>(width) * height * 8;
            const VkDeviceSize uiBytes = static_cast<VkDeviceSize>(width) * height * 4;
            if (!makeStaging(sceneBytes, mSceneStageBuf, mSceneStageMem, mSceneStageMapped) ||
                !makeStaging(uiBytes, mUiStageBuf, mUiStageMem, mUiStageMapped))
            {
                if (gl.glBindFramebuffer) gl.glBindFramebuffer(GL_DRAW_FRAMEBUFFER, static_cast<GLuint>(prevDraw));
                return false;
            }

            if (gl.glGenBuffers && gl.glBindBuffer && gl.glBufferData)
            {
                GLint prevPbo = 0;
                gl.glGetIntegerv(GL_PIXEL_PACK_BUFFER_BINDING, &prevPbo);
                gl.glGenBuffers(2, mScenePbo);
                gl.glGenBuffers(2, mUiPbo);
                for (int i = 0; i < 2; ++i)
                {
                    gl.glBindBuffer(GL_PIXEL_PACK_BUFFER, mScenePbo[i]);
                    gl.glBufferData(GL_PIXEL_PACK_BUFFER, static_cast<std::ptrdiff_t>(sceneBytes), nullptr, GL_STREAM_READ);
                    gl.glBindBuffer(GL_PIXEL_PACK_BUFFER, mUiPbo[i]);
                    gl.glBufferData(GL_PIXEL_PACK_BUFFER, static_cast<std::ptrdiff_t>(uiBytes), nullptr, GL_STREAM_READ);
                }
                gl.glBindBuffer(GL_PIXEL_PACK_BUFFER, static_cast<GLuint>(prevPbo));
            }
            if (!TransitionPboImagesInitialLayout())
            {
                if (gl.glBindFramebuffer) gl.glBindFramebuffer(GL_DRAW_FRAMEBUFFER, static_cast<GLuint>(prevDraw));
                return false;
            }
            mBackend = VkTransferBackend::Pbo;
        }

        if (gl.glBindFramebuffer)
            gl.glBindFramebuffer(GL_DRAW_FRAMEBUFFER, static_cast<GLuint>(prevDraw));

        const VkImageLayout sampleLayout = (mBackend == VkTransferBackend::ExtMemoryFd)
            ? VK_IMAGE_LAYOUT_GENERAL
            : VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;

        VkDescriptorImageInfo imgInfo[2]{};
        imgInfo[0] = { mSampler, mSceneImg.view, sampleLayout };
        imgInfo[1] = { mSampler, mUiImg.view, sampleLayout };

        VkWriteDescriptorSet wds[2]{};
        for (int i = 0; i < 2; ++i)
        {
            wds[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            wds[i].dstSet = mDescSet;
            wds[i].dstBinding = static_cast<uint32_t>(i);
            wds[i].descriptorCount = 1;
            wds[i].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
            wds[i].pImageInfo = &imgInfo[i];
        }
        mVk->vkUpdateDescriptorSets(mDevice, 2, wds, 0, nullptr);

        LogInfo("[Linux] Initialized transfer backend: %s (%dx%d, extSem=%d)",
            BackendName(), width, height, mUseExtSem ? 1 : 0);
        return true;
    }

    bool VkHdrPresenter::Initialize(
        const SdlVulkanTarget& target, int width, int height, int swapInterval, const GlInteropProcs& gl, const Config& cfg)
    {
        Shutdown(&gl);
        mTarget = target;
        mWidth = width;
        mHeight = height;
        mSwapInterval = swapInterval;

        if (!LoadVulkanLibrary())
            return false;
        if (!CreateInstanceAndSurface(target))
            return false;
        if (!SelectPhysicalDeviceAndCreateDevice(gl))
            return false;
        if (!CreateSwapchainAndRenderPass(width, height, swapInterval, cfg))
            return false;
        if (!CreateTransferResources(width, height, gl, cfg))
            return false;

        mInitialized = true;
        mSwapchainValid = true;
        return true;
    }

    bool VkHdrPresenter::Resize(int width, int height, int swapInterval, const GlInteropProcs& gl, const Config& cfg)
    {
        if (!mInitialized)
            return Initialize(mTarget, width, height, swapInterval, gl, cfg);

        mSwapchainValid = false;
        if (width < 64 || height < 64)
            return false;

        mWidth = width;
        mHeight = height;
        if (!CreateSwapchainAndRenderPass(width, height, swapInterval, cfg))
            return false;
        if (!CreateTransferResources(width, height, gl, cfg))
            return false;

        mSwapchainValid = true;
        return true;
    }

    void VkHdrPresenter::Shutdown(const GlInteropProcs* gl)
    {
        DestroyTransferResources(gl);
        DestroySwapchain();

        if (mDevice && mVk)
        {
            if (mInFlightFence) mVk->vkDestroyFence(mDevice, mInFlightFence, nullptr);
            if (mImageAvailSem) mVk->vkDestroySemaphore(mDevice, mImageAvailSem, nullptr);
            if (mCmdPool) mVk->vkDestroyCommandPool(mDevice, mCmdPool, nullptr);
            if (mPipeLayout) mVk->vkDestroyPipelineLayout(mDevice, mPipeLayout, nullptr);
            if (mDescPool) mVk->vkDestroyDescriptorPool(mDevice, mDescPool, nullptr);
            if (mDescLayout) mVk->vkDestroyDescriptorSetLayout(mDevice, mDescLayout, nullptr);
            if (mSampler) mVk->vkDestroySampler(mDevice, mSampler, nullptr);
            mVk->vkDestroyDevice(mDevice, nullptr);
        }
        if (mInstance && mVk)
        {
            if (mSurface) mVk->vkDestroySurfaceKHR(mInstance, mSurface, nullptr);
            mVk->vkDestroyInstance(mInstance, nullptr);
        }

        mInFlightFence = VK_NULL_HANDLE;
        mImageAvailSem = VK_NULL_HANDLE;
        mCmdPool = VK_NULL_HANDLE;
        mCmdBuf = VK_NULL_HANDLE;
        mPipeLayout = VK_NULL_HANDLE;
        mDescPool = VK_NULL_HANDLE;
        mDescSet = VK_NULL_HANDLE;
        mDescLayout = VK_NULL_HANDLE;
        mSampler = VK_NULL_HANDLE;
        mDevice = VK_NULL_HANDLE;
        mPhysDev = VK_NULL_HANDLE;
        mSurface = VK_NULL_HANDLE;
        mInstance = VK_NULL_HANDLE;
        mInitialized = false;
        mSwapchainValid = false;
        mGlUuidMatched = false;

        delete mVk;
        mVk = nullptr;
        if (mVkLib)
        {
            dlclose(mVkLib);
            mVkLib = nullptr;
        }
    }

    bool VkHdrPresenter::TransferFrame(const GlInteropProcs& gl, GLuint sceneFbo, GLuint uiFbo, bool hasUiOverlay)
    {
        GLint prevRead = 0, prevDraw = 0;
        gl.glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &prevRead);
        gl.glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &prevDraw);

        if (mBackend == VkTransferBackend::ExtMemoryFd)
        {
            const GLboolean scissorWasOn = gl.glIsEnabled ? gl.glIsEnabled(GL_SCISSOR_TEST) : GL_FALSE;
            if (scissorWasOn && gl.glDisable)
                gl.glDisable(GL_SCISSOR_TEST);

            gl.glBindFramebuffer(GL_READ_FRAMEBUFFER, sceneFbo);
            gl.glBindFramebuffer(GL_DRAW_FRAMEBUFFER, mSceneImg.glFbo);
            gl.glBlitFramebuffer(0, 0, mWidth, mHeight, 0, 0, mWidth, mHeight, GL_COLOR_BUFFER_BIT, GL_NEAREST);

            if (hasUiOverlay && uiFbo != 0)
            {
                gl.glBindFramebuffer(GL_READ_FRAMEBUFFER, uiFbo);
                gl.glBindFramebuffer(GL_DRAW_FRAMEBUFFER, mUiImg.glFbo);
                gl.glBlitFramebuffer(0, 0, mWidth, mHeight, 0, 0, mWidth, mHeight, GL_COLOR_BUFFER_BIT, GL_NEAREST);
            }

            if (scissorWasOn && gl.glEnable)
                gl.glEnable(GL_SCISSOR_TEST);

            if (mUseExtSem && mGlSignalSem && gl.glSignalSemaphoreEXT)
            {
                GLuint texs[2] = { mSceneImg.glTex, mUiImg.glTex };
                GLenum layouts[2] = { GL_LAYOUT_GENERAL_EXT, GL_LAYOUT_GENERAL_EXT };
                gl.glSignalSemaphoreEXT(mGlSignalSem, 0, nullptr, 2u, texs, layouts);
                gl.glFlush();
            }
            else
            {
                gl.glFinish();
            }
        }
        else if (mBackend == VkTransferBackend::Pbo)
        {
            const int cur = mPboIdx;
            const int prev = 1 - mPboIdx;
            GLint prevPbo = 0;
            GLint packAlign = 4, packRowLen = 0, packSkipRows = 0, packSkipPix = 0, packSwap = 0;
            gl.glGetIntegerv(GL_PIXEL_PACK_BUFFER_BINDING, &prevPbo);
            gl.glGetIntegerv(GL_PACK_ALIGNMENT, &packAlign);
            gl.glGetIntegerv(GL_PACK_ROW_LENGTH, &packRowLen);
            gl.glGetIntegerv(GL_PACK_SKIP_ROWS, &packSkipRows);
            gl.glGetIntegerv(GL_PACK_SKIP_PIXELS, &packSkipPix);
            gl.glGetIntegerv(GL_PACK_SWAP_BYTES, &packSwap);

            if (gl.glPixelStorei)
            {
                gl.glPixelStorei(GL_PACK_ALIGNMENT, 1);
                gl.glPixelStorei(GL_PACK_ROW_LENGTH, 0);
                gl.glPixelStorei(GL_PACK_SKIP_ROWS, 0);
                gl.glPixelStorei(GL_PACK_SKIP_PIXELS, 0);
                gl.glPixelStorei(GL_PACK_SWAP_BYTES, 0);
            }

            gl.glBindFramebuffer(GL_READ_FRAMEBUFFER, sceneFbo);
            gl.glBindBuffer(GL_PIXEL_PACK_BUFFER, mScenePbo[cur]);
            gl.glReadPixels(0, 0, mWidth, mHeight, GL_RGBA, GL_HALF_FLOAT, nullptr);
            if (hasUiOverlay && uiFbo != 0)
            {
                gl.glBindFramebuffer(GL_READ_FRAMEBUFFER, uiFbo);
                gl.glBindBuffer(GL_PIXEL_PACK_BUFFER, mUiPbo[cur]);
                gl.glReadPixels(0, 0, mWidth, mHeight, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
            }

            const int readIdx = mPboPrimed ? prev : cur;
            gl.glBindBuffer(GL_PIXEL_PACK_BUFFER, mScenePbo[readIdx]);
            if (void* p = gl.glMapBuffer(GL_PIXEL_PACK_BUFFER, GL_READ_ONLY))
            {
                std::memcpy(mSceneStageMapped, p, static_cast<size_t>(mWidth) * mHeight * 8);
                gl.glUnmapBuffer(GL_PIXEL_PACK_BUFFER);
            }
            if (hasUiOverlay && uiFbo != 0)
            {
                gl.glBindBuffer(GL_PIXEL_PACK_BUFFER, mUiPbo[readIdx]);
                if (void* p = gl.glMapBuffer(GL_PIXEL_PACK_BUFFER, GL_READ_ONLY))
                {
                    std::memcpy(mUiStageMapped, p, static_cast<size_t>(mWidth) * mHeight * 4);
                    gl.glUnmapBuffer(GL_PIXEL_PACK_BUFFER);
                }
            }

            if (gl.glPixelStorei)
            {
                gl.glPixelStorei(GL_PACK_ALIGNMENT, packAlign);
                gl.glPixelStorei(GL_PACK_ROW_LENGTH, packRowLen);
                gl.glPixelStorei(GL_PACK_SKIP_ROWS, packSkipRows);
                gl.glPixelStorei(GL_PACK_SKIP_PIXELS, packSkipPix);
                gl.glPixelStorei(GL_PACK_SWAP_BYTES, packSwap);
            }
            gl.glBindBuffer(GL_PIXEL_PACK_BUFFER, static_cast<GLuint>(prevPbo));
            mPboIdx = prev;
            mPboPrimed = true;
        }

        gl.glBindFramebuffer(GL_READ_FRAMEBUFFER, static_cast<GLuint>(prevRead));
        gl.glBindFramebuffer(GL_DRAW_FRAMEBUFFER, static_cast<GLuint>(prevDraw));
        return mBackend != VkTransferBackend::Unset;
    }

    bool VkHdrPresenter::Present(
        const GlInteropProcs& gl,
        GLuint sceneFbo,
        GLuint uiFbo,
        bool sceneIsLinearHdr,
        bool hasUiOverlay,
        float scenePaperWhiteNits,
        const Config& cfg)
    {
        if (!IsSwapchainValid())
            return false;

        // 1. Wait for previous Vulkan frame to finish BEFORE touching shared images / staging buffers (fixes H1).
        VkResult wr = mVk->vkWaitForFences(mDevice, 1, &mInFlightFence, VK_TRUE, kWaitTimeoutNs);
        if (wr == VK_TIMEOUT)
        {
            LogWarn("[Linux] vkWaitForFences timed out; skipping frame.");
            return true;
        }
        if (wr != VK_SUCCESS)
            return false;

        // 2. Acquire swapchain image BEFORE resetting fence or signaling GL->VK semaphore (fixes C3 + H1).
        uint32_t imgIdx = 0;
        VkResult ar = mVk->vkAcquireNextImageKHR(mDevice, mSwapchain, kWaitTimeoutNs, mImageAvailSem, VK_NULL_HANDLE, &imgIdx);
        if (ar == VK_TIMEOUT)
            return true; // Window hidden/occluded on Wayland: keep fence signaled and skip frame.
        if (ar == VK_ERROR_OUT_OF_DATE_KHR || (ar != VK_SUCCESS && ar != VK_SUBOPTIMAL_KHR))
            return false;

        // 3. Now safe for OpenGL to overwrite the shared image / staging buffer.
        const bool wasPboPrimed = mPboPrimed;
        if (!TransferFrame(gl, sceneFbo, uiFbo, hasUiOverlay))
            return false;

        const bool effectiveSceneLinearHdr = (mBackend == VkTransferBackend::Pbo && wasPboPrimed)
            ? mPboPrevSceneIsLinearHdr : sceneIsLinearHdr;
        const bool effectiveHasUiOverlay = (mBackend == VkTransferBackend::Pbo && wasPboPrimed)
            ? mPboPrevHasUiOverlay : hasUiOverlay;
        if (mBackend == VkTransferBackend::Pbo)
        {
            mPboPrevSceneIsLinearHdr = sceneIsLinearHdr;
            mPboPrevHasUiOverlay = hasUiOverlay;
        }

        mVk->vkResetCommandBuffer(mCmdBuf, 0);
        VkCommandBufferBeginInfo bi{
            VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO, nullptr, VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT, nullptr
        };
        mVk->vkBeginCommandBuffer(mCmdBuf, &bi);

        if (mBackend == VkTransferBackend::Pbo)
        {
            auto stageCopy = [&](VkBuffer buf, VkImage img) {
                VkImageMemoryBarrier b1{};
                b1.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
                b1.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
                b1.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
                b1.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
                b1.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
                b1.image = img;
                b1.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
                b1.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
                mVk->vkCmdPipelineBarrier(mCmdBuf, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1, &b1);

                VkBufferImageCopy reg{};
                reg.imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
                reg.imageExtent = { static_cast<uint32_t>(mWidth), static_cast<uint32_t>(mHeight), 1 };
                mVk->vkCmdCopyBufferToImage(mCmdBuf, buf, img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &reg);

                VkImageMemoryBarrier b2 = b1;
                b2.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
                b2.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
                b2.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
                b2.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
                mVk->vkCmdPipelineBarrier(mCmdBuf, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, 0, 0, nullptr, 0, nullptr, 1, &b2);
            };
            stageCopy(mSceneStageBuf, mSceneImg.image);
            if (effectiveHasUiOverlay)
                stageCopy(mUiStageBuf, mUiImg.image);
        }
        else if (mBackend == VkTransferBackend::ExtMemoryFd)
        {
            // Acquire external ownership from OpenGL; srcStageMask matches mGlToVkSem wait stage (fixes H-c).
            VkImageMemoryBarrier acq[2]{};
            for (int i = 0; i < 2; ++i)
            {
                acq[i].sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
                acq[i].oldLayout = VK_IMAGE_LAYOUT_GENERAL;
                acq[i].newLayout = VK_IMAGE_LAYOUT_GENERAL;
                acq[i].srcQueueFamilyIndex = VK_QUEUE_FAMILY_EXTERNAL;
                acq[i].dstQueueFamilyIndex = mQueueFamily;
                acq[i].image = (i == 0) ? mSceneImg.image : mUiImg.image;
                acq[i].subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
                acq[i].dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
            }
            mVk->vkCmdPipelineBarrier(
                mCmdBuf,
                VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                0, 0, nullptr, 0, nullptr, 2, acq);
        }

        VkRenderPassBeginInfo rpbi{};
        rpbi.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
        rpbi.renderPass = mRenderPass;
        rpbi.framebuffer = mSwapFramebuffers[imgIdx];
        rpbi.renderArea = { { 0, 0 }, mSwapExtent };
        mVk->vkCmdBeginRenderPass(mCmdBuf, &rpbi, VK_SUBPASS_CONTENTS_INLINE);

        mVk->vkCmdBindPipeline(mCmdBuf, VK_PIPELINE_BIND_POINT_GRAPHICS, mPipeline);
        mVk->vkCmdBindDescriptorSets(mCmdBuf, VK_PIPELINE_BIND_POINT_GRAPHICS, mPipeLayout, 0, 1, &mDescSet, 0, nullptr);

        VkViewport vp{ 0.0f, 0.0f, static_cast<float>(mSwapExtent.width), static_cast<float>(mSwapExtent.height), 0.0f, 1.0f };
        VkRect2D sc{ { 0, 0 }, mSwapExtent };
        mVk->vkCmdSetViewport(mCmdBuf, 0, 1, &vp);
        mVk->vkCmdSetScissor(mCmdBuf, 0, 1, &sc);

        PushConstants pc{};
        pc.fallbackUiNits = cfg.uiPaperWhiteNits;
        pc.fallbackSdrNits = cfg.fallbackSdrPaperWhiteNits;
        pc.sceneIsLinearHdr = effectiveSceneLinearHdr ? 1u : 0u;
        pc.hasUiOverlay = effectiveHasUiOverlay ? 1u : 0u;
        pc.outMode = mOutMode;
        pc.scenePaperWhiteNits = scenePaperWhiteNits;
        mVk->vkCmdPushConstants(mCmdBuf, mPipeLayout, VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(pc), &pc);
        mVk->vkCmdDraw(mCmdBuf, 3, 1, 0, 0);

        mVk->vkCmdEndRenderPass(mCmdBuf);

        if (mBackend == VkTransferBackend::ExtMemoryFd)
        {
            // Release external ownership back to OpenGL (fixes M2).
            VkImageMemoryBarrier rel[2]{};
            for (int i = 0; i < 2; ++i)
            {
                rel[i].sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
                rel[i].oldLayout = VK_IMAGE_LAYOUT_GENERAL;
                rel[i].newLayout = VK_IMAGE_LAYOUT_GENERAL;
                rel[i].srcQueueFamilyIndex = mQueueFamily;
                rel[i].dstQueueFamilyIndex = VK_QUEUE_FAMILY_EXTERNAL;
                rel[i].image = (i == 0) ? mSceneImg.image : mUiImg.image;
                rel[i].subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
                rel[i].srcAccessMask = VK_ACCESS_SHADER_READ_BIT;
            }
            mVk->vkCmdPipelineBarrier(
                mCmdBuf,
                VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT,
                0, 0, nullptr, 0, nullptr, 2, rel);
        }

        mVk->vkEndCommandBuffer(mCmdBuf);

        VkSemaphore waitSems[2] = { mImageAvailSem, mGlToVkSem };
        VkPipelineStageFlags waitStages[2] = { VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT };
        const uint32_t waitCount = (mBackend == VkTransferBackend::ExtMemoryFd && mUseExtSem && mGlToVkSem) ? 2u : 1u;
        VkSemaphore renderDoneSem = mRenderDoneSems[imgIdx];

        VkSubmitInfo si{};
        si.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
        si.waitSemaphoreCount = waitCount;
        si.pWaitSemaphores = waitSems;
        si.pWaitDstStageMask = waitStages;
        si.commandBufferCount = 1;
        si.pCommandBuffers = &mCmdBuf;
        si.signalSemaphoreCount = 1;
        si.pSignalSemaphores = &renderDoneSem;

        // 4. Reset fence ONLY immediately before vkQueueSubmit; recreate if submit fails (fixes C3).
        mVk->vkResetFences(mDevice, 1, &mInFlightFence);
        if (mVk->vkQueueSubmit(mQueue, 1, &si, mInFlightFence) != VK_SUCCESS)
        {
            LogError("[Linux] vkQueueSubmit failed; recreating fence.");
            RecreateInFlightFenceSignaled();
            return false;
        }

        VkPresentInfoKHR pi{};
        pi.sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR;
        pi.waitSemaphoreCount = 1;
        pi.pWaitSemaphores = &renderDoneSem;
        pi.swapchainCount = 1;
        pi.pSwapchains = &mSwapchain;
        pi.pImageIndices = &imgIdx;
        VkResult pr = mVk->vkQueuePresentKHR(mQueue, &pi);
        if (pr == VK_ERROR_OUT_OF_DATE_KHR || pr == VK_SUBOPTIMAL_KHR || ar == VK_SUBOPTIMAL_KHR)
            return false;
        return pr == VK_SUCCESS;
    }
}
