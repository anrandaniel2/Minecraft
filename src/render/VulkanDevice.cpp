#include "render/VulkanDevice.h"
#include "render/ShaderBytecode.h"
#include "core/Log.h"

#include <algorithm>
#include <array>
#include <cstring>
#include <dlfcn.h>

#ifdef __ANDROID__
#include <android/native_window.h>
#endif

namespace obsidian::render {
namespace {

#define VK_CHECK(call, msg) do { VkResult r_ = (call); if (r_ != VK_SUCCESS) { Log::error(std::string(msg) + " (VkResult " + std::to_string(r_) + ")"); return false; } } while (0)
#define LOAD_INST(name) fn_.load(instance_, "vk" #name, fn_.name)
#define LOAD_DEV(name) fn_.loadDev(device_, "vk" #name, fn_.name)

constexpr VkFormat kDepthFormat = VK_FORMAT_D32_SFLOAT;

} // namespace

VulkanDevice::~VulkanDevice() {
    waitIdle();
    destroySwapchain();
    destroyDepth();
    if (ubo_) { fn_.destroyBuffer(device_, ubo_, nullptr); fn_.freeMemory(device_, uboMemory_, nullptr); }
    if (opaquePipeline_) fn_.destroyPipeline(device_, opaquePipeline_, nullptr);
    if (translucentPipeline_) fn_.destroyPipeline(device_, translucentPipeline_, nullptr);
    if (uiPipeline_) fn_.destroyPipeline(device_, uiPipeline_, nullptr);
    if (pipelineLayout_) fn_.destroyPipelineLayout(device_, pipelineLayout_, nullptr);
    if (descLayout_) fn_.destroyDescriptorSetLayout(device_, descLayout_, nullptr);
    if (descPool_) fn_.destroyDescriptorPool(device_, descPool_, nullptr);
    if (chunkVert_) fn_.destroyShaderModule(device_, chunkVert_, nullptr);
    if (chunkFrag_) fn_.destroyShaderModule(device_, chunkFrag_, nullptr);
    if (uiVert_) fn_.destroyShaderModule(device_, uiVert_, nullptr);
    if (uiFrag_) fn_.destroyShaderModule(device_, uiFrag_, nullptr);
    if (renderPass_) fn_.destroyRenderPass(device_, renderPass_, nullptr);
    if (imageAvailable_) fn_.destroySemaphore(device_, imageAvailable_, nullptr);
    if (renderFinished_) fn_.destroySemaphore(device_, renderFinished_, nullptr);
    if (frameFence_) fn_.destroyFence(device_, frameFence_, nullptr);
    if (cmdPool_) fn_.destroyCommandPool(device_, cmdPool_, nullptr);
    if (device_) fn_.destroyDevice(device_, nullptr);
    if (surface_) fn_.destroySurfaceKHR(instance_, surface_, nullptr);
    if (instance_) fn_.destroyInstance(instance_, nullptr);
    if (lib_) dlclose(lib_);
}

bool VulkanDevice::loadGlobal() {
#ifdef __ANDROID__
    fn_.getInstanceProcAddr = reinterpret_cast<PFN_vkGetInstanceProcAddr>(dlsym(RTLD_DEFAULT, "vkGetInstanceProcAddr"));
    if (!fn_.getInstanceProcAddr) lib_ = dlopen("libvulkan.so", RTLD_NOW | RTLD_LOCAL);
#else
    lib_ = dlopen("libvulkan.so.1", RTLD_NOW | RTLD_LOCAL);
    if (!lib_) lib_ = dlopen("libvulkan.so", RTLD_NOW | RTLD_LOCAL);
#endif
    if (lib_ && !fn_.getInstanceProcAddr)
        fn_.getInstanceProcAddr = reinterpret_cast<PFN_vkGetInstanceProcAddr>(dlsym(lib_, "vkGetInstanceProcAddr"));
    if (!fn_.getInstanceProcAddr) {
        Log::warn("Vulkan loader not found; renderer unavailable on this host");
        return false;
    }
    fn_.enumerateInstanceExtensionProperties = reinterpret_cast<PFN_vkEnumerateInstanceExtensionProperties>(
        fn_.getInstanceProcAddr(nullptr, "vkEnumerateInstanceExtensionProperties"));
    fn_.createInstance = reinterpret_cast<PFN_vkCreateInstance>(
        fn_.getInstanceProcAddr(nullptr, "vkCreateInstance"));
    return fn_.createInstance != nullptr;
}

bool VulkanDevice::loadInstanceFunctions() {
    bool ok = true;
    ok &= LOAD_INST(getDeviceProcAddr);
    ok &= LOAD_INST(enumerateDeviceExtensionProperties);
    ok &= LOAD_INST(destroyInstance);
    ok &= LOAD_INST(enumeratePhysicalDevices);
    ok &= LOAD_INST(getPhysicalDeviceProperties);
    ok &= LOAD_INST(getPhysicalDeviceFeatures);
    ok &= LOAD_INST(getPhysicalDeviceQueueFamilyProperties);
    ok &= LOAD_INST(getPhysicalDeviceMemoryProperties);
    ok &= LOAD_INST(getPhysicalDeviceFormatProperties);
    ok &= LOAD_INST(createDevice);
    ok &= LOAD_INST(destroyDevice);
    ok &= LOAD_INST(destroySurfaceKHR);
    ok &= LOAD_INST(getPhysicalDeviceSurfaceSupportKHR);
    ok &= LOAD_INST(getPhysicalDeviceSurfaceCapabilitiesKHR);
    ok &= LOAD_INST(getPhysicalDeviceSurfaceFormatsKHR);
#if !defined(__ANDROID__)
    if (kind_ == SurfaceKind::Xlib) ok &= LOAD_INST(createXlibSurfaceKHR);
#endif
#ifdef __ANDROID__
    if (kind_ == SurfaceKind::Android) ok &= LOAD_INST(createAndroidSurfaceKHR);
#endif
    return ok;
}

bool VulkanDevice::loadDeviceFunctions() {
    bool ok = true;
    ok &= LOAD_DEV(getDeviceQueue);
    ok &= LOAD_DEV(deviceWaitIdle);
    ok &= LOAD_DEV(createSwapchainKHR);
    ok &= LOAD_DEV(destroySwapchainKHR);
    ok &= LOAD_DEV(getSwapchainImagesKHR);
    ok &= LOAD_DEV(acquireNextImageKHR);
    ok &= LOAD_DEV(queuePresentKHR);
    ok &= LOAD_DEV(createImageView);
    ok &= LOAD_DEV(destroyImageView);
    ok &= LOAD_DEV(createImage);
    ok &= LOAD_DEV(destroyImage);
    ok &= LOAD_DEV(getImageMemoryRequirements);
    ok &= LOAD_DEV(createBuffer);
    ok &= LOAD_DEV(destroyBuffer);
    ok &= LOAD_DEV(getBufferMemoryRequirements);
    ok &= LOAD_DEV(allocateMemory);
    ok &= LOAD_DEV(freeMemory);
    ok &= LOAD_DEV(bindBufferMemory);
    ok &= LOAD_DEV(bindImageMemory);
    ok &= LOAD_DEV(mapMemory);
    ok &= LOAD_DEV(unmapMemory);
    ok &= LOAD_DEV(createSampler);
    ok &= LOAD_DEV(destroySampler);
    ok &= LOAD_DEV(createRenderPass);
    ok &= LOAD_DEV(destroyRenderPass);
    ok &= LOAD_DEV(createFramebuffer);
    ok &= LOAD_DEV(destroyFramebuffer);
    ok &= LOAD_DEV(createShaderModule);
    ok &= LOAD_DEV(destroyShaderModule);
    ok &= LOAD_DEV(createDescriptorSetLayout);
    ok &= LOAD_DEV(destroyDescriptorSetLayout);
    ok &= LOAD_DEV(createPipelineLayout);
    ok &= LOAD_DEV(destroyPipelineLayout);
    ok &= LOAD_DEV(createGraphicsPipelines);
    ok &= LOAD_DEV(destroyPipeline);
    ok &= LOAD_DEV(createDescriptorPool);
    ok &= LOAD_DEV(destroyDescriptorPool);
    ok &= LOAD_DEV(allocateDescriptorSets);
    ok &= LOAD_DEV(updateDescriptorSets);
    ok &= LOAD_DEV(createCommandPool);
    ok &= LOAD_DEV(destroyCommandPool);
    ok &= LOAD_DEV(allocateCommandBuffers);
    ok &= LOAD_DEV(freeCommandBuffers);
    ok &= LOAD_DEV(beginCommandBuffer);
    ok &= LOAD_DEV(endCommandBuffer);
    ok &= LOAD_DEV(queueSubmit);
    ok &= LOAD_DEV(cmdBeginRenderPass);
    ok &= LOAD_DEV(cmdEndRenderPass);
    ok &= LOAD_DEV(cmdBindPipeline);
    ok &= LOAD_DEV(cmdBindVertexBuffers);
    ok &= LOAD_DEV(cmdBindIndexBuffer);
    ok &= LOAD_DEV(cmdBindDescriptorSets);
    ok &= LOAD_DEV(cmdDraw);
    ok &= LOAD_DEV(cmdDrawIndexed);
    ok &= LOAD_DEV(cmdSetViewport);
    ok &= LOAD_DEV(cmdSetScissor);
    ok &= LOAD_DEV(cmdPipelineBarrier);
    ok &= LOAD_DEV(cmdCopyBufferToImage);
    ok &= LOAD_DEV(cmdClearColorImage);
    ok &= LOAD_DEV(createFence);
    ok &= LOAD_DEV(destroyFence);
    ok &= LOAD_DEV(waitForFences);
    ok &= LOAD_DEV(resetFences);
    ok &= LOAD_DEV(createSemaphore);
    ok &= LOAD_DEV(destroySemaphore);
    return ok;
}

uint32_t VulkanDevice::memoryType(uint32_t typeBits, VkMemoryPropertyFlags props) const {
    VkPhysicalDeviceMemoryProperties mp{};
    fn_.getPhysicalDeviceMemoryProperties(phys_, &mp);
    for (uint32_t i = 0; i < mp.memoryTypeCount; ++i) {
        if ((typeBits & (1u << i)) && (mp.memoryTypes[i].propertyFlags & props) == props) return i;
    }
    return 0;
}

bool VulkanDevice::init(SurfaceKind kind, void* surfaceData, uint32_t width, uint32_t height) {
    kind_ = kind;
    width_ = std::max(1u, width);
    height_ = std::max(1u, height);
    if (!loadGlobal()) return false;

    std::vector<const char*> exts = {VK_KHR_SURFACE_EXTENSION_NAME};
#if !defined(__ANDROID__)
    if (kind == SurfaceKind::Xlib) exts.push_back(VK_KHR_XLIB_SURFACE_EXTENSION_NAME);
#endif
#ifdef __ANDROID__
    if (kind == SurfaceKind::Android) exts.push_back(VK_KHR_ANDROID_SURFACE_EXTENSION_NAME);
#endif

    // Verify each requested extension is actually available before enabling
    // it; vkCreateInstance fails if any enabled extension is unsupported.
    {
        uint32_t availCount = 0;
        fn_.enumerateInstanceExtensionProperties(nullptr, &availCount, nullptr);
        std::vector<VkExtensionProperties> avail(availCount);
        fn_.enumerateInstanceExtensionProperties(nullptr, &availCount, avail.data());
        std::vector<std::string> availNames;
        for (auto& p : avail) availNames.emplace_back(p.extensionName);
        std::vector<const char*> filtered;
        for (auto* e : exts) {
            if (std::find(availNames.begin(), availNames.end(), e) != availNames.end()) {
                filtered.push_back(e);
            } else {
                Log::warn("Vulkan extension not available: " + std::string(e));
            }
        }
        exts = std::move(filtered);
        if (kind != SurfaceKind::Offscreen && exts.empty()) {
            Log::error("No surface extensions available; renderer unavailable");
            return false;
        }
    }

    VkApplicationInfo ai{VK_STRUCTURE_TYPE_APPLICATION_INFO};
    ai.pApplicationName = "Obsidian";
    ai.apiVersion = VK_API_VERSION_1_1;
    VkInstanceCreateInfo ici{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
    ici.pApplicationInfo = &ai;
    ici.enabledExtensionCount = uint32_t(exts.size());
    ici.ppEnabledExtensionNames = exts.data();
    VK_CHECK(fn_.createInstance(&ici, nullptr, &instance_), "vkCreateInstance");
    if (!loadInstanceFunctions()) { Log::error("Vulkan instance function load failed"); return false; }

#if !defined(__ANDROID__)
    if (kind == SurfaceKind::Xlib && surfaceData) {
        auto* xs = static_cast<XlibSurface*>(surfaceData);
        VkXlibSurfaceCreateInfoKHR sci{VK_STRUCTURE_TYPE_XLIB_SURFACE_CREATE_INFO_KHR};
        sci.dpy = static_cast<Display*>(xs->display);
        sci.window = xs->window;
        VK_CHECK(fn_.createXlibSurfaceKHR(instance_, &sci, nullptr, &surface_), "createXlibSurfaceKHR");
    }
#endif
#ifdef __ANDROID__
    else if (kind == SurfaceKind::Android && surfaceData) {
        VkAndroidSurfaceCreateInfoKHR sci{VK_STRUCTURE_TYPE_ANDROID_SURFACE_CREATE_INFO_KHR};
        sci.window = static_cast<ANativeWindow*>(surfaceData);
        VK_CHECK(fn_.createAndroidSurfaceKHR(instance_, &sci, nullptr, &surface_), "createAndroidSurfaceKHR");
    }
#endif

    uint32_t physCount = 0;
    fn_.enumeratePhysicalDevices(instance_, &physCount, nullptr);
    if (!physCount) { Log::error("No Vulkan physical devices"); return false; }
    std::vector<VkPhysicalDevice> physList(physCount);
    fn_.enumeratePhysicalDevices(instance_, &physCount, physList.data());
    for (auto p : physList) {
        VkPhysicalDeviceProperties props{};
        fn_.getPhysicalDeviceProperties(p, &props);
        bool discrete = props.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU;
        if (!phys_ || discrete) { phys_ = p; adapterName_ = props.deviceName; }
    }
    Log::info("Vulkan adapter: " + adapterName_);

    uint32_t qCount = 0;
    fn_.getPhysicalDeviceQueueFamilyProperties(phys_, &qCount, nullptr);
    std::vector<VkQueueFamilyProperties> qProps(qCount);
    fn_.getPhysicalDeviceQueueFamilyProperties(phys_, &qCount, qProps.data());
    queueFamily_ = 0;
    for (uint32_t i = 0; i < qCount; ++i) {
        if (qProps[i].queueFlags & VK_QUEUE_GRAPHICS_BIT) {
            VkBool32 present = VK_FALSE;
            if (surface_) fn_.getPhysicalDeviceSurfaceSupportKHR(phys_, i, surface_, &present);
            if (!surface_ || present) { queueFamily_ = i; break; }
        }
    }
    float prio = 1.0f;
    VkDeviceQueueCreateInfo qci{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
    qci.queueFamilyIndex = queueFamily_;
    qci.queueCount = 1;
    qci.pQueuePriorities = &prio;
    VkDeviceCreateInfo dci{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
    dci.queueCreateInfoCount = 1;
    dci.pQueueCreateInfos = &qci;
    std::vector<const char*> devExts = {VK_KHR_SWAPCHAIN_EXTENSION_NAME};
    if (surface_) {
        // Verify swapchain extension is available on this device.
        uint32_t devExtCount = 0;
        fn_.enumerateDeviceExtensionProperties(phys_, nullptr, &devExtCount, nullptr);
        std::vector<VkExtensionProperties> devExtProps(devExtCount);
        fn_.enumerateDeviceExtensionProperties(phys_, nullptr, &devExtCount, devExtProps.data());
        std::vector<std::string> devAvail;
        for (auto& p : devExtProps) devAvail.emplace_back(p.extensionName);
        std::vector<const char*> filteredDev;
        for (auto* e : devExts) {
            if (std::find(devAvail.begin(), devAvail.end(), e) != devAvail.end()) {
                filteredDev.push_back(e);
            } else {
                Log::error("Vulkan device extension not available: " + std::string(e));
            }
        }
        devExts = std::move(filteredDev);
        if (devExts.empty()) { Log::error("Swapchain extension unavailable; renderer cannot present"); return false; }
        dci.enabledExtensionCount = uint32_t(devExts.size());
        dci.ppEnabledExtensionNames = devExts.data();
    }
    VK_CHECK(fn_.createDevice(phys_, &dci, nullptr, &device_), "vkCreateDevice");
    if (!loadDeviceFunctions()) { Log::error("Vulkan device function load failed"); return false; }
    fn_.getDeviceQueue(device_, queueFamily_, 0, &queue_);

    VkCommandPoolCreateInfo cp{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
    cp.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    cp.queueFamilyIndex = queueFamily_;
    VK_CHECK(fn_.createCommandPool(device_, &cp, nullptr, &cmdPool_), "vkCreateCommandPool");

    if (surface_) {
        if (!createSwapchain()) return false;
    }
    if (!createDepth()) return false;
    if (!createRenderPassAndPipelines()) return false;

    VkBufferCreateInfo uboInfo{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    uboInfo.size = 256;
    uboInfo.usage = VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT;
    VK_CHECK(fn_.createBuffer(device_, &uboInfo, nullptr, &ubo_), "create UBO");
    VkMemoryRequirements mr{};
    fn_.getBufferMemoryRequirements(device_, ubo_, &mr);
    VkMemoryAllocateInfo ma{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    ma.allocationSize = mr.size;
    ma.memoryTypeIndex = memoryType(mr.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    VK_CHECK(fn_.allocateMemory(device_, &ma, nullptr, &uboMemory_), "alloc UBO memory");
    fn_.bindBufferMemory(device_, ubo_, uboMemory_, 0);

    VkCommandBufferAllocateInfo cb{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
    cb.commandPool = cmdPool_;
    cb.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    cb.commandBufferCount = 1;
    VK_CHECK(fn_.allocateCommandBuffers(device_, &cb, &cmd_), "allocate command buffer");

    VkSemaphoreCreateInfo sci{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
    VK_CHECK(fn_.createSemaphore(device_, &sci, nullptr, &imageAvailable_), "create semaphore");
    VK_CHECK(fn_.createSemaphore(device_, &sci, nullptr, &renderFinished_), "create semaphore");
    VkFenceCreateInfo fci{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
    fci.flags = VK_FENCE_CREATE_SIGNALED_BIT;
    VK_CHECK(fn_.createFence(device_, &fci, nullptr, &frameFence_), "create fence");

    ready_ = true;
    return true;
}

bool VulkanDevice::createSwapchain() {
    uint32_t fmtCount = 0;
    fn_.getPhysicalDeviceSurfaceFormatsKHR(phys_, surface_, &fmtCount, nullptr);
    if (!fmtCount) return false;
    std::vector<VkSurfaceFormatKHR> formats(fmtCount);
    fn_.getPhysicalDeviceSurfaceFormatsKHR(phys_, surface_, &fmtCount, formats.data());
    swapFormat_ = formats[0].format;
    VkColorSpaceKHR colorSpace = formats[0].colorSpace;
    for (auto& f : formats) {
        if (f.format == VK_FORMAT_B8G8R8A8_SRGB || f.format == VK_FORMAT_R8G8B8A8_SRGB) {
            swapFormat_ = f.format; colorSpace = f.colorSpace; break;
        }
    }
    VkSurfaceCapabilitiesKHR caps{};
    fn_.getPhysicalDeviceSurfaceCapabilitiesKHR(phys_, surface_, &caps);
    VkExtent2D extent = caps.currentExtent;
    if (extent.width == 0xffffffff) { extent.width = width_; extent.height = height_; }
    width_ = extent.width; height_ = extent.height;
    uint32_t imgCount = std::clamp<uint32_t>(2, caps.minImageCount, caps.maxImageCount ? caps.maxImageCount : 4);
    VkSwapchainCreateInfoKHR sci{VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR};
    sci.surface = surface_;
    sci.minImageCount = imgCount;
    sci.imageFormat = swapFormat_;
    sci.imageColorSpace = colorSpace;
    sci.imageExtent = extent;
    sci.imageArrayLayers = 1;
    sci.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
    sci.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
    sci.preTransform = caps.currentTransform;
    sci.compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
    sci.presentMode = VK_PRESENT_MODE_FIFO_KHR;
    sci.clipped = VK_TRUE;
    VK_CHECK(fn_.createSwapchainKHR(device_, &sci, nullptr, &swapchain_), "createSwapchainKHR");

    uint32_t n = 0;
    fn_.getSwapchainImagesKHR(device_, swapchain_, &n, nullptr);
    swapImages_.resize(n);
    fn_.getSwapchainImagesKHR(device_, swapchain_, &n, swapImages_.data());
    swapViews_.resize(n);
    for (uint32_t i = 0; i < n; ++i) {
        VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
        vi.image = swapImages_[i];
        vi.viewType = VK_IMAGE_VIEW_TYPE_2D;
        vi.format = swapFormat_;
        vi.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        VK_CHECK(fn_.createImageView(device_, &vi, nullptr, &swapViews_[i]), "create swap image view");
    }
    return true;
}

void VulkanDevice::destroySwapchain() {
    for (auto& fb : framebuffers_) if (fb) fn_.destroyFramebuffer(device_, fb, nullptr);
    framebuffers_.clear();
    for (auto& v : swapViews_) if (v) fn_.destroyImageView(device_, v, nullptr);
    swapViews_.clear();
    swapImages_.clear();
    if (swapchain_) fn_.destroySwapchainKHR(device_, swapchain_, nullptr);
    swapchain_ = VK_NULL_HANDLE;
}

bool VulkanDevice::createDepth() {
    VkImageCreateInfo ii{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    ii.imageType = VK_IMAGE_TYPE_2D;
    ii.format = kDepthFormat;
    ii.extent = {width_, height_, 1};
    ii.mipLevels = 1; ii.arrayLayers = 1;
    ii.samples = VK_SAMPLE_COUNT_1_BIT;
    ii.tiling = VK_IMAGE_TILING_OPTIMAL;
    ii.usage = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT;
    VK_CHECK(fn_.createImage(device_, &ii, nullptr, &depthImage_), "create depth image");
    VkMemoryRequirements mr{};
    fn_.getImageMemoryRequirements(device_, depthImage_, &mr);
    VkMemoryAllocateInfo ma{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    ma.allocationSize = mr.size;
    ma.memoryTypeIndex = memoryType(mr.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    VK_CHECK(fn_.allocateMemory(device_, &ma, nullptr, &depthMemory_), "alloc depth");
    fn_.bindImageMemory(device_, depthImage_, depthMemory_, 0);
    VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
    vi.image = depthImage_;
    vi.viewType = VK_IMAGE_VIEW_TYPE_2D;
    vi.format = kDepthFormat;
    vi.subresourceRange = {VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, 0, 1};
    VK_CHECK(fn_.createImageView(device_, &vi, nullptr, &depthView_), "create depth view");
    return true;
}

void VulkanDevice::destroyDepth() {
    if (depthView_) fn_.destroyImageView(device_, depthView_, nullptr);
    if (depthImage_) fn_.destroyImage(device_, depthImage_, nullptr);
    if (depthMemory_) fn_.freeMemory(device_, depthMemory_, nullptr);
    depthView_ = VK_NULL_HANDLE; depthImage_ = VK_NULL_HANDLE; depthMemory_ = VK_NULL_HANDLE;
}

bool VulkanDevice::createRenderPassAndPipelines() {
    VkAttachmentDescription color{VK_STRUCTURE_TYPE_ATTACHMENT_DESCRIPTION_2};
    color.format = surface_ ? swapFormat_ : VK_FORMAT_R8G8B8A8_UNORM;
    color.samples = VK_SAMPLE_COUNT_1_BIT;
    color.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    color.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    color.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    color.finalLayout = surface_ ? VK_IMAGE_LAYOUT_PRESENT_SRC_KHR : VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    VkAttachmentDescription depth{VK_STRUCTURE_TYPE_ATTACHMENT_DESCRIPTION_2};
    depth.format = kDepthFormat;
    depth.samples = VK_SAMPLE_COUNT_1_BIT;
    depth.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    depth.storeOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    depth.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    depth.finalLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
    VkAttachmentReference cr{0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
    VkAttachmentReference dr{1, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL};
    VkSubpassDescription sub{VK_STRUCTURE_TYPE_SUBPASS_DESCRIPTION_2};
    sub.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
    sub.colorAttachmentCount = 1; sub.pColorAttachments = &cr;
    sub.pDepthStencilAttachment = &dr;
    VkRenderPassCreateInfo rp{VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO};
    VkAttachmentDescription atts[2] = {color, depth};
    rp.attachmentCount = 2; rp.pAttachments = atts;
    rp.subpassCount = 1; rp.pSubpasses = &sub;
    VK_CHECK(fn_.createRenderPass(device_, &rp, nullptr, &renderPass_), "create render pass");

    auto module = [&](const uint32_t* code, uint32_t size, VkShaderModule& m) {
        VkShaderModuleCreateInfo mci{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
        mci.codeSize = size; mci.pCode = code;
        return fn_.createShaderModule(device_, &mci, nullptr, &m) == VK_SUCCESS;
    };
    if (!module(shader::chunk_vert, shader::chunk_vert_size, chunkVert_) ||
        !module(shader::chunk_frag, shader::chunk_frag_size, chunkFrag_) ||
        !module(shader::ui_vert, shader::ui_vert_size, uiVert_) ||
        !module(shader::ui_frag, shader::ui_frag_size, uiFrag_)) {
        Log::error("Failed to create Vulkan shader modules"); return false;
    }

    VkDescriptorSetLayoutBinding bindings[2]{};
    bindings[0] = {0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1, VK_SHADER_STAGE_ALL_GRAPHICS, nullptr};
    bindings[1] = {1, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr};
    VkDescriptorSetLayoutCreateInfo dsl{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    dsl.bindingCount = 2; dsl.pBindings = bindings;
    VK_CHECK(fn_.createDescriptorSetLayout(device_, &dsl, nullptr, &descLayout_), "create descriptor layout");
    VkDescriptorPoolSize poolSizes[2] = {
        {VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 4},
        {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 4}
    };
    VkDescriptorPoolCreateInfo dpi{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
    dpi.maxSets = 4; dpi.poolSizeCount = 2; dpi.pPoolSizes = poolSizes;
    VK_CHECK(fn_.createDescriptorPool(device_, &dpi, nullptr, &descPool_), "create descriptor pool");
    VkDescriptorSetAllocateInfo dai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
    dai.descriptorPool = descPool_; dai.descriptorSetCount = 1; dai.pSetLayouts = &descLayout_;
    VK_CHECK(fn_.allocateDescriptorSets(device_, &dai, &descSet_), "allocate descriptor set");

    VkPipelineLayoutCreateInfo pli{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    pli.setLayoutCount = 1; pli.pSetLayouts = &descLayout_;
    VK_CHECK(fn_.createPipelineLayout(device_, &pli, nullptr, &pipelineLayout_), "create pipeline layout");

    auto makeShaderStage = [](VkShaderModule m, VkShaderStageFlagBits stage) {
        VkPipelineShaderStageCreateInfo s{VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO};
        s.stage = stage; s.module = m; s.pName = "main";
        return s;
    };

    // Chunk pipeline: 36-byte interleaved Vertex struct
    VkVertexInputBindingDescription vbind{0, 36, VK_VERTEX_INPUT_RATE_VERTEX};
    VkVertexInputAttributeDescription vattrs[4] = {
        {0, 0, VK_FORMAT_R32G32B32_SFLOAT, 0},
        {1, 0, VK_FORMAT_R32G32B32_SFLOAT, 12},
        {2, 0, VK_FORMAT_R32G32_SFLOAT, 24},
        {3, 0, VK_FORMAT_R8G8B8A8_UNORM, 32}
    };
    VkPipelineVertexInputStateCreateInfo vis{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
    vis.vertexBindingDescriptionCount = 1; vis.pVertexBindingDescriptions = &vbind;
    vis.vertexAttributeDescriptionCount = 4; vis.pVertexAttributeDescriptions = vattrs;
    VkPipelineInputAssemblyStateCreateInfo ias{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
    ias.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    VkViewport vp{0, 0, float(width_), float(height_), 0, 1};
    VkRect2D sc{{0, 0}, {width_, height_}};
    VkPipelineViewportStateCreateInfo vs{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
    vs.viewportCount = 1; vs.pViewports = &vp; vs.scissorCount = 1; vs.pScissors = &sc;
    VkPipelineRasterizationStateCreateInfo rs{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
    rs.cullMode = VK_CULL_MODE_BACK_BIT;
    rs.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
    rs.lineWidth = 1.0f;
    VkPipelineMultisampleStateCreateInfo ms{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
    ms.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
    VkPipelineDepthStencilStateCreateInfo ds{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
    ds.depthTestEnable = VK_TRUE; ds.depthWriteEnable = VK_TRUE;
    ds.depthCompareOp = VK_COMPARE_OP_LESS;
    VkPipelineColorBlendAttachmentState cba{};
    cba.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
    VkPipelineColorBlendStateCreateInfo cbs{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
    cbs.attachmentCount = 1; cbs.pAttachments = &cba;

    auto buildPipeline = [&](VkShaderModule vsMod, VkShaderModule fsMod,
                             const VkPipelineVertexInputStateCreateInfo* vertexState,
                             VkCullModeFlags cull, bool blend,
                             VkPipeline& pipeline) {
        VkPipelineShaderStageCreateInfo stages[2] = {
            makeShaderStage(vsMod, VK_SHADER_STAGE_VERTEX_BIT),
            makeShaderStage(fsMod, VK_SHADER_STAGE_FRAGMENT_BIT)
        };
        VkPipelineRasterizationStateCreateInfo r = rs;
        r.cullMode = cull;
        VkPipelineColorBlendAttachmentState b = cba;
        if (blend) {
            b.blendEnable = VK_TRUE;
            b.srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
            b.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
            b.colorBlendOp = VK_BLEND_OP_ADD;
            b.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
            b.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
        }
        VkPipelineColorBlendStateCreateInfo cb = cbs;
        cb.pAttachments = &b;
        VkGraphicsPipelineCreateInfo pci{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
        pci.stageCount = 2; pci.pStages = stages;
        pci.pVertexInputState = vertexState;
        pci.pInputAssemblyState = &ias;
        pci.pViewportState = &vs;
        pci.pRasterizationState = &r;
        pci.pMultisampleState = &ms;
        pci.pDepthStencilState = &ds;
        pci.pColorBlendState = &cb;
        pci.layout = pipelineLayout_;
        pci.renderPass = renderPass_;
        pci.subpass = 0;
        return fn_.createGraphicsPipelines(device_, VK_NULL_HANDLE, 1, &pci, nullptr, &pipeline) == VK_SUCCESS;
    };

    if (!buildPipeline(chunkVert_, chunkFrag_, &vis, VK_CULL_MODE_BACK_BIT, false, opaquePipeline_) ||
        !buildPipeline(chunkVert_, chunkFrag_, &vis, VK_CULL_MODE_NONE, true, translucentPipeline_)) {
        Log::error("Failed to create chunk pipelines"); return false;
    }
    VkPipelineVertexInputStateCreateInfo uiVis{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
    VkVertexInputBindingDescription uib{0, 20, VK_VERTEX_INPUT_RATE_VERTEX};
    VkVertexInputAttributeDescription uia[3] = {
        {0, 0, VK_FORMAT_R32G32_SFLOAT, 0},
        {1, 0, VK_FORMAT_R32G32_SFLOAT, 8},
        {2, 0, VK_FORMAT_R8G8B8A8_UNORM, 16}
    };
    uiVis.vertexBindingDescriptionCount = 1; uiVis.pVertexBindingDescriptions = &uib;
    uiVis.vertexAttributeDescriptionCount = 3; uiVis.pVertexAttributeDescriptions = uia;
    VkPipelineDepthStencilStateCreateInfo uiDs{};
    VkPipelineColorBlendAttachmentState uiBlend = cba;
    uiBlend.blendEnable = VK_TRUE;
    uiBlend.srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
    uiBlend.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    VkPipelineColorBlendStateCreateInfo uiCbs = cbs;
    uiCbs.pAttachments = &uiBlend;
    VkPipelineShaderStageCreateInfo uiStages[2] = {
        makeShaderStage(uiVert_, VK_SHADER_STAGE_VERTEX_BIT),
        makeShaderStage(uiFrag_, VK_SHADER_STAGE_FRAGMENT_BIT)
    };
    VkGraphicsPipelineCreateInfo uiPci{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
    uiPci.stageCount = 2; uiPci.pStages = uiStages;
    uiPci.pVertexInputState = &uiVis;
    uiPci.pInputAssemblyState = &ias;
    uiPci.pViewportState = &vs;
    uiPci.pRasterizationState = &rs;
    uiPci.pMultisampleState = &ms;
    uiPci.pDepthStencilState = &uiDs;
    uiPci.pColorBlendState = &uiCbs;
    uiPci.layout = pipelineLayout_; uiPci.renderPass = renderPass_;
    VK_CHECK(fn_.createGraphicsPipelines(device_, VK_NULL_HANDLE, 1, &uiPci, nullptr, &uiPipeline_), "create UI pipeline");

    if (surface_) {
        framebuffers_.resize(swapViews_.size());
        for (size_t i = 0; i < swapViews_.size(); ++i) {
            VkImageView atts[2] = {swapViews_[i], depthView_};
            VkFramebufferCreateInfo fbi{VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO};
            fbi.renderPass = renderPass_;
            fbi.attachmentCount = 2; fbi.pAttachments = atts;
            fbi.width = width_; fbi.height = height_; fbi.layers = 1;
            VK_CHECK(fn_.createFramebuffer(device_, &fbi, nullptr, &framebuffers_[i]), "create framebuffer");
        }
    } else {
        // Offscreen framebuffer for headless host rendering (Vulkan surface-less).
        VkImage colorImg = VK_NULL_HANDLE;
        VkDeviceMemory colorMem = VK_NULL_HANDLE;
        VkImageView colorView = VK_NULL_HANDLE;
        VkImageCreateInfo ii{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
        ii.imageType = VK_IMAGE_TYPE_2D; ii.format = VK_FORMAT_R8G8B8A8_UNORM;
        ii.extent = {width_, height_, 1}; ii.mipLevels = 1; ii.arrayLayers = 1;
        ii.samples = VK_SAMPLE_COUNT_1_BIT; ii.tiling = VK_IMAGE_TILING_OPTIMAL;
        ii.usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
        VK_CHECK(fn_.createImage(device_, &ii, nullptr, &colorImg), "offscreen color image");
        VkMemoryRequirements mr{};
        fn_.getImageMemoryRequirements(device_, colorImg, &mr);
        VkMemoryAllocateInfo ma{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
        ma.allocationSize = mr.size;
        ma.memoryTypeIndex = memoryType(mr.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
        VK_CHECK(fn_.allocateMemory(device_, &ma, nullptr, &colorMem), "offscreen color memory");
        fn_.bindImageMemory(device_, colorImg, colorMem, 0);
        VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
        vi.image = colorImg; vi.viewType = VK_IMAGE_VIEW_TYPE_2D;
        vi.format = VK_FORMAT_R8G8B8A8_UNORM;
        vi.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        VK_CHECK(fn_.createImageView(device_, &vi, nullptr, &colorView), "offscreen color view");
        VkImageView atts[2] = {colorView, depthView_};
        VkFramebufferCreateInfo fbi{VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO};
        fbi.renderPass = renderPass_; fbi.attachmentCount = 2; fbi.pAttachments = atts;
        fbi.width = width_; fbi.height = height_; fbi.layers = 1;
        VkFramebuffer fb = VK_NULL_HANDLE;
        VK_CHECK(fn_.createFramebuffer(device_, &fbi, nullptr, &fb), "offscreen framebuffer");
        framebuffers_.push_back(fb);
        swapImages_.push_back(colorImg);
        swapViews_.push_back(colorView);
    }
    return true;
}

void VulkanDevice::resize(uint32_t w, uint32_t h) {
    if (!ready_ || w == width_ && h == height_) return;
    waitIdle();
    destroySwapchain();
    destroyDepth();
    width_ = std::max(1u, w); height_ = std::max(1u, h);
    if (surface_) createSwapchain();
    createDepth();
    createRenderPassAndPipelines();
}

bool VulkanDevice::createBuffer(const void* data, size_t size, GpuBuffer& out) {
    out = {};
    if (!ready_ || size == 0) return false;
    VkBufferCreateInfo bi{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    bi.size = size;
    bi.usage = VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT;
    VK_CHECK(fn_.createBuffer(device_, &bi, nullptr, &out.buffer), "create vertex buffer");
    VkMemoryRequirements mr{};
    fn_.getBufferMemoryRequirements(device_, out.buffer, &mr);
    VkMemoryAllocateInfo ma{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    ma.allocationSize = mr.size;
    ma.memoryTypeIndex = memoryType(mr.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    VK_CHECK(fn_.allocateMemory(device_, &ma, nullptr, &out.memory), "alloc vertex memory");
    fn_.bindBufferMemory(device_, out.buffer, out.memory, 0);
    void* mapped = nullptr;
    VK_CHECK(fn_.mapMemory(device_, out.memory, 0, size, 0, &mapped), "map vertex memory");
    std::memcpy(mapped, data, size);
    fn_.unmapMemory(device_, out.memory);
    out.size = size;
    return true;
}

void VulkanDevice::destroyBuffer(GpuBuffer& buf) {
    if (buf.buffer) fn_.destroyBuffer(device_, buf.buffer, nullptr);
    if (buf.memory) fn_.freeMemory(device_, buf.memory, nullptr);
    buf = {};
}

bool VulkanDevice::createTextureRgba(const uint8_t* pixels, uint32_t w, uint32_t h, GpuTexture& out) {
    out = {};
    if (!ready_) return false;
    size_t size = size_t(w) * h * 4;
    VkBuffer staging = VK_NULL_HANDLE;
    VkDeviceMemory stagingMem = VK_NULL_HANDLE;
    VkBufferCreateInfo bi{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    bi.size = size; bi.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
    VK_CHECK(fn_.createBuffer(device_, &bi, nullptr, &staging), "create staging buffer");
    VkMemoryRequirements mr{};
    fn_.getBufferMemoryRequirements(device_, staging, &mr);
    VkMemoryAllocateInfo ma{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    ma.allocationSize = mr.size;
    ma.memoryTypeIndex = memoryType(mr.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    VK_CHECK(fn_.allocateMemory(device_, &ma, nullptr, &stagingMem), "alloc staging");
    fn_.bindBufferMemory(device_, staging, stagingMem, 0);
    void* dst = nullptr;
    fn_.mapMemory(device_, stagingMem, 0, size, 0, &dst);
    std::memcpy(dst, pixels, size);
    fn_.unmapMemory(device_, stagingMem);

    VkImageCreateInfo ii{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    ii.imageType = VK_IMAGE_TYPE_2D;
    ii.format = VK_FORMAT_R8G8B8A8_UNORM;
    ii.extent = {w, h, 1};
    ii.mipLevels = 1; ii.arrayLayers = 1;
    ii.samples = VK_SAMPLE_COUNT_1_BIT;
    ii.tiling = VK_IMAGE_TILING_OPTIMAL;
    ii.usage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
    ii.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    VK_CHECK(fn_.createImage(device_, &ii, nullptr, &out.image), "create texture image");
    fn_.getImageMemoryRequirements(device_, out.image, &mr);
    ma.allocationSize = mr.size;
    ma.memoryTypeIndex = memoryType(mr.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    VK_CHECK(fn_.allocateMemory(device_, &ma, nullptr, &out.memory), "alloc texture memory");
    fn_.bindImageMemory(device_, out.image, out.memory, 0);

    VkCommandBuffer cb = VK_NULL_HANDLE;
    VkCommandBufferAllocateInfo cbi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
    cbi.commandPool = cmdPool_; cbi.commandBufferCount = 1;
    fn_.allocateCommandBuffers(device_, &cbi, &cb);
    VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    fn_.beginCommandBuffer(cb, &begin);
    VkBufferImageCopy region{};
    region.bufferOffset = 0;
    region.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    region.imageExtent = {w, h, 1};
    fn_.cmdCopyBufferToImage(cb, staging, out.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);
    fn_.endCommandBuffer(cb);
    VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};
    si.commandBufferCount = 1; si.pCommandBuffers = &cb;
    fn_.queueSubmit(queue_, 1, &si, VK_NULL_HANDLE);
    fn_.deviceWaitIdle(device_);
    fn_.freeCommandBuffers(device_, cmdPool_, 1, &cb);

    fn_.destroyBuffer(device_, staging, nullptr);
    fn_.freeMemory(device_, stagingMem, nullptr);

    VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
    vi.image = out.image; vi.viewType = VK_IMAGE_VIEW_TYPE_2D;
    vi.format = VK_FORMAT_R8G8B8A8_UNORM;
    vi.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    VK_CHECK(fn_.createImageView(device_, &vi, nullptr, &out.view), "create texture view");
    VkSamplerCreateInfo sm{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
    sm.magFilter = VK_FILTER_LINEAR; sm.minFilter = VK_FILTER_LINEAR;
    sm.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    sm.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    VK_CHECK(fn_.createSampler(device_, &sm, nullptr, &out.sampler), "create sampler");
    return true;
}

void VulkanDevice::destroyTexture(GpuTexture& tex) {
    if (tex.view) fn_.destroyImageView(device_, tex.view, nullptr);
    if (tex.sampler) fn_.destroySampler(device_, tex.sampler, nullptr);
    if (tex.image) fn_.destroyImage(device_, tex.image, nullptr);
    if (tex.memory) fn_.freeMemory(device_, tex.memory, nullptr);
    tex = {};
}

bool VulkanDevice::beginFrame(float cr, float cg, float cb) {
    if (!ready_ || frameActive_) return false;
    fn_.waitForFences(device_, 1, &frameFence_, VK_TRUE, UINT64_MAX);
    fn_.resetFences(device_, 1, &frameFence_);
    if (surface_) {
        VkResult r = fn_.acquireNextImageKHR(device_, swapchain_, UINT64_MAX, imageAvailable_, VK_NULL_HANDLE, &imageIndex_);
        if (r != VK_SUCCESS && r != VK_SUBOPTIMAL_KHR) return false;
    } else imageIndex_ = 0;

    VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    if (fn_.beginCommandBuffer(cmd_, &bi) != VK_SUCCESS) return false;

    VkClearValue clears[2]{};
    clears[0].color = {cr, cg, cb, 1.0f};
    clears[1].depthStencil = {1.0f, 0};
    VkRenderPassBeginInfo rbi{VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO};
    rbi.renderPass = renderPass_;
    rbi.framebuffer = framebuffers_[imageIndex_];
    rbi.renderArea = {{0, 0}, {width_, height_}};
    rbi.clearValueCount = 2;
    rbi.pClearValues = clears;
    fn_.cmdBeginRenderPass(cmd_, &rbi, VK_SUBPASS_CONTENTS_INLINE);
    VkViewport vp{0, 0, float(width_), float(height_), 0, 1};
    VkRect2D sc{{0, 0}, {width_, height_}};
    fn_.cmdSetViewport(cmd_, 0, 1, &vp);
    fn_.cmdSetScissor(cmd_, 0, 1, &sc);
    frameActive_ = true;
    return true;
}

void VulkanDevice::setDescriptor(const void* uboData, size_t uboSize, VkImageView imageView, VkSampler sampler) {
    void* dst = nullptr;
    fn_.mapMemory(device_, uboMemory_, 0, uboSize, 0, &dst);
    std::memcpy(dst, uboData, uboSize);
    fn_.unmapMemory(device_, uboMemory_);
    VkDescriptorBufferInfo binfo{ubo_, 0, 256};
    VkDescriptorImageInfo iinfo{sampler, imageView, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
    VkWriteDescriptorSet writes[2]{};
    writes[0] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, descSet_, 0, 0, 1, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, nullptr, &binfo, nullptr};
    writes[1] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, descSet_, 1, 0, 1, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, &iinfo, nullptr, nullptr};
    fn_.updateDescriptorSets(device_, 2, writes, 0, nullptr);
    fn_.cmdBindDescriptorSets(cmd_, VK_PIPELINE_BIND_POINT_GRAPHICS, pipelineLayout_, 0, 1, &descSet_, 0, nullptr);
}

void VulkanDevice::bindChunkPipeline(bool translucent) {
    fn_.cmdBindPipeline(cmd_, VK_PIPELINE_BIND_POINT_GRAPHICS, translucent ? translucentPipeline_ : opaquePipeline_);
}
void VulkanDevice::bindUiPipeline() {
    fn_.cmdBindPipeline(cmd_, VK_PIPELINE_BIND_POINT_GRAPHICS, uiPipeline_);
}
void VulkanDevice::draw(const GpuBuffer& vertices, uint32_t vertexCount) {
    drawOffset(vertices, 0, vertexCount);
}
void VulkanDevice::drawOffset(const GpuBuffer& vertices, uint32_t firstVertex, uint32_t vertexCount) {
    if (!frameActive_ || !vertices.buffer || !vertexCount) return;
    VkDeviceSize off = VkDeviceSize(firstVertex) * 36;
    fn_.cmdBindVertexBuffers(cmd_, 0, 1, &vertices.buffer, &off);
    fn_.cmdDraw(cmd_, vertexCount, 1, 0, 0);
}
bool VulkanDevice::endFrame() {
    if (!frameActive_) return false;
    fn_.cmdEndRenderPass(cmd_);
    if (fn_.endCommandBuffer(cmd_) != VK_SUCCESS) { frameActive_ = false; return false; }
    VkSemaphore waitSem = surface_ ? imageAvailable_ : VK_NULL_HANDLE;
    VkSemaphore signalSem = surface_ ? renderFinished_ : VK_NULL_HANDLE;
    VkPipelineStageFlags waitStage = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};
    si.waitSemaphoreCount = waitSem ? 1 : 0;
    si.pWaitSemaphores = &waitSem;
    si.pWaitDstStageMask = &waitStage;
    si.commandBufferCount = 1; si.pCommandBuffers = &cmd_;
    si.signalSemaphoreCount = signalSem ? 1 : 0;
    si.pSignalSemaphores = &signalSem;
    if (fn_.queueSubmit(queue_, 1, &si, frameFence_) != VK_SUCCESS) { frameActive_ = false; return false; }
    if (surface_) {
        VkPresentInfoKHR pi{VK_STRUCTURE_TYPE_PRESENT_INFO_KHR};
        pi.waitSemaphoreCount = 1; pi.pWaitSemaphores = &renderFinished_;
        pi.swapchainCount = 1; pi.pSwapchains = &swapchain_; pi.pImageIndices = &imageIndex_;
        VkResult r = fn_.queuePresentKHR(queue_, &pi);
        if (r != VK_SUCCESS && r != VK_SUBOPTIMAL_KHR) { frameActive_ = false; return false; }
    }
    frameActive_ = false;
    return true;
}
void VulkanDevice::waitIdle() {
    if (device_ && fn_.deviceWaitIdle) fn_.deviceWaitIdle(device_);
}

} // namespace obsidian::render
