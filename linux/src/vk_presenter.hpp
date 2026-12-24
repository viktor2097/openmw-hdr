#pragma once

#include "linux_config.hpp"

#include <GL/gl.h>
#include <cstdint>
#include <vector>

#define VK_NO_PROTOTYPES
#define VK_USE_PLATFORM_XLIB_KHR
#define VK_USE_PLATFORM_WAYLAND_KHR
#include <vulkan/vulkan.h>

namespace omwhdr
{
    struct GlInteropProcs
    {
        void (*glGenTextures)(GLsizei, GLuint*) = nullptr;
        void (*glDeleteTextures)(GLsizei, const GLuint*) = nullptr;
        void (*glBindTexture)(GLenum, GLuint) = nullptr;
        void (*glTexParameteri)(GLenum, GLenum, GLint) = nullptr;
        void (*glGetIntegerv)(GLenum, GLint*) = nullptr;
        const GLubyte* (*glGetString)(GLenum) = nullptr;
        GLenum (*glGetError)() = nullptr;
        void (*glFlush)() = nullptr;
        void (*glFinish)() = nullptr;
        void (*glReadPixels)(GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, void*) = nullptr;

        void (*glGenFramebuffers)(GLsizei, GLuint*) = nullptr;
        void (*glDeleteFramebuffers)(GLsizei, const GLuint*) = nullptr;
        void (*glBindFramebuffer)(GLenum, GLuint) = nullptr;
        void (*glFramebufferTexture2D)(GLenum, GLenum, GLenum, GLuint, GLint) = nullptr;
        void (*glBlitFramebuffer)(GLint, GLint, GLint, GLint, GLint, GLint, GLint, GLint, GLbitfield, GLenum) = nullptr;

        void (*glGenBuffers)(GLsizei, GLuint*) = nullptr;
        void (*glDeleteBuffers)(GLsizei, const GLuint*) = nullptr;
        void (*glBindBuffer)(GLenum, GLuint) = nullptr;
        void (*glBufferData)(GLenum, std::ptrdiff_t, const void*, GLenum) = nullptr;
        void* (*glMapBuffer)(GLenum, GLenum) = nullptr;
        GLboolean (*glUnmapBuffer)(GLenum) = nullptr;

        void (*glGetUnsignedBytevEXT)(GLenum, GLubyte*) = nullptr;
        void (*glGetUnsignedBytei_vEXT)(GLenum, GLuint, GLubyte*) = nullptr;
        void (*glCreateMemoryObjectsEXT)(GLsizei, GLuint*) = nullptr;
        void (*glDeleteMemoryObjectsEXT)(GLsizei, const GLuint*) = nullptr;
        void (*glImportMemoryFdEXT)(GLuint, std::uint64_t, GLenum, GLint) = nullptr;
        void (*glTexStorageMem2DEXT)(GLenum, GLsizei, GLenum, GLsizei, GLsizei, GLuint, std::uint64_t) = nullptr;
        void (*glMemoryObjectParameterivEXT)(GLuint, GLenum, const GLint*) = nullptr;
        void (*glGenSemaphoresEXT)(GLsizei, GLuint*) = nullptr;
        void (*glDeleteSemaphoresEXT)(GLsizei, const GLuint*) = nullptr;
        void (*glImportSemaphoreFdEXT)(GLuint, GLenum, GLint) = nullptr;
        void (*glSignalSemaphoreEXT)(GLuint, GLuint, const GLuint*, GLuint, const GLuint*, const GLenum*) = nullptr;
        void (*glWaitSemaphoreEXT)(GLuint, GLuint, const GLuint*, GLuint, const GLuint*, const GLenum*) = nullptr;
    };

    enum class LinuxWindowType
    {
        Unset,
        Xlib,
        Wayland
    };

    struct LinuxWindowTarget
    {
        LinuxWindowType type = LinuxWindowType::Unset;
        Display* xDisplay = nullptr;
        Window xWindow = 0;
        wl_display* wlDisplay = nullptr;
        wl_surface* wlSurface = nullptr;
    };

    enum class VkTransferBackend
    {
        Unset,
        ExtMemoryFd,
        Pbo
    };

    class VkHdrPresenter
    {
    public:
        VkHdrPresenter() = default;
        ~VkHdrPresenter();

        VkHdrPresenter(const VkHdrPresenter&) = delete;
        VkHdrPresenter& operator=(const VkHdrPresenter&) = delete;

        bool Initialize(const LinuxWindowTarget& target, int width, int height, const GlInteropProcs& gl, const Config& cfg);
        bool Resize(int width, int height, const GlInteropProcs& gl, const Config& cfg);
        void Shutdown(const GlInteropProcs* gl);

        bool Present(
            const GlInteropProcs& gl,
            GLuint sceneFbo,
            GLuint uiFbo,
            bool sceneIsLinearHdr,
            bool hasUiOverlay,
            const Config& cfg);

        bool IsInitialized() const { return mInitialized; }
        bool IsHdrSwapchain() const { return mOutMode != 2; }
        int Width() const { return mWidth; }
        int Height() const { return mHeight; }
        const char* BackendName() const;

    private:
        struct SharedImage
        {
            VkImage image = VK_NULL_HANDLE;
            VkDeviceMemory memory = VK_NULL_HANDLE;
            VkImageView view = VK_NULL_HANDLE;
            VkDeviceSize memSize = 0;
            GLuint glMemObj = 0;
            GLuint glTex = 0;
            GLuint glFbo = 0;
        };

        bool LoadVulkanLibrary();
        bool CreateInstanceAndSurface(const LinuxWindowTarget& target);
        bool SelectPhysicalDeviceAndCreateDevice(const GlInteropProcs& gl);
        bool CreateSwapchainAndRenderPass(int width, int height, const Config& cfg);
        void DestroySwapchain();
        bool CreatePipeline();
        bool CreateTransferResources(int width, int height, const GlInteropProcs& gl, const Config& cfg);
        void DestroyTransferResources(const GlInteropProcs* gl);

        bool CreateSharedImage(int w, int h, VkFormat vkFmt, GLenum glInternalFmt, bool externalFd, SharedImage& out, const GlInteropProcs& gl);
        void DestroySharedImage(SharedImage& img, const GlInteropProcs* gl);
        uint32_t FindMemoryType(uint32_t typeBits, VkMemoryPropertyFlags props) const;

        bool TransferFrame(const GlInteropProcs& gl, GLuint sceneFbo, GLuint uiFbo, bool hasUiOverlay);
        bool RenderAndPresent(bool sceneIsLinearHdr, bool hasUiOverlay, const Config& cfg);

        void* mVkLib = nullptr;
        struct VkProcs* mVk = nullptr;

        LinuxWindowTarget mTarget{};
        int mWidth = 0;
        int mHeight = 0;
        bool mInitialized = false;
        VkTransferBackend mBackend = VkTransferBackend::Unset;
        uint32_t mOutMode = 0; // 0 = scRGB, 1 = HDR10 PQ, 2 = SDR

        VkInstance mInstance = VK_NULL_HANDLE;
        VkSurfaceKHR mSurface = VK_NULL_HANDLE;
        VkPhysicalDevice mPhysDev = VK_NULL_HANDLE;
        VkDevice mDevice = VK_NULL_HANDLE;
        uint32_t mQueueFamily = 0;
        VkQueue mQueue = VK_NULL_HANDLE;
        VkPhysicalDeviceMemoryProperties mMemProps{};

        VkSwapchainKHR mSwapchain = VK_NULL_HANDLE;
        VkFormat mSwapFormat = VK_FORMAT_UNDEFINED;
        VkColorSpaceKHR mSwapColorSpace = VK_COLOR_SPACE_SRGB_NONLINEAR_KHR;
        VkExtent2D mSwapExtent{};
        std::vector<VkImage> mSwapImages;
        std::vector<VkImageView> mSwapViews;
        std::vector<VkFramebuffer> mSwapFramebuffers;

        VkRenderPass mRenderPass = VK_NULL_HANDLE;
        VkDescriptorSetLayout mDescLayout = VK_NULL_HANDLE;
        VkPipelineLayout mPipeLayout = VK_NULL_HANDLE;
        VkPipeline mPipeline = VK_NULL_HANDLE;
        VkSampler mSampler = VK_NULL_HANDLE;
        VkDescriptorPool mDescPool = VK_NULL_HANDLE;
        VkDescriptorSet mDescSet = VK_NULL_HANDLE;

        VkCommandPool mCmdPool = VK_NULL_HANDLE;
        VkCommandBuffer mCmdBuf = VK_NULL_HANDLE;
        VkSemaphore mImageAvailSem = VK_NULL_HANDLE;
        VkSemaphore mRenderDoneSem = VK_NULL_HANDLE;
        VkFence mInFlightFence = VK_NULL_HANDLE;

        // Shared / staged scene & UI images
        SharedImage mSceneImg{};
        SharedImage mUiImg{};
        bool mImagesInitializedLayout = false;

        // Optional external semaphore GL -> VK sync
        bool mUseExtSem = false;
        VkSemaphore mGlToVkSem = VK_NULL_HANDLE;
        GLuint mGlSignalSem = 0;

        // PBO fallback staging buffers
        VkBuffer mSceneStageBuf = VK_NULL_HANDLE;
        VkDeviceMemory mSceneStageMem = VK_NULL_HANDLE;
        void* mSceneStageMapped = nullptr;
        VkBuffer mUiStageBuf = VK_NULL_HANDLE;
        VkDeviceMemory mUiStageMem = VK_NULL_HANDLE;
        void* mUiStageMapped = nullptr;
        GLuint mScenePbo[2] = { 0, 0 };
        GLuint mUiPbo[2] = { 0, 0 };
        int mPboIdx = 0;
        bool mPboPrimed = false;
    };
}
