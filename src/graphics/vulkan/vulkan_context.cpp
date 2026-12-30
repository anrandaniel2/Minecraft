#include "vulkan_context.hpp"

#include "../../engine/core/log.hpp"

#include <cstring>
#include <stdexcept>

#if defined(OBSIDIAN_HAS_VULKAN)
#include <vulkan/vulkan.h>

namespace obsidian {

struct VulkanContext::Impl {
    VkInstance instance = VK_NULL_HANDLE;
    VkSurfaceKHR surface = VK_NULL_HANDLE;
    VkPhysicalDevice physical = VK_NULL_HANDLE;
    VkDevice device = VK_NULL_HANDLE;
    uint32_t graphics_family = UINT32_MAX;
    uint32_t present_family = UINT32_MAX;
    VkQueue graphics_queue = VK_NULL_HANDLE;
    VkQueue present_queue = VK_NULL_HANDLE;
    VkFormat colour_format = VK_FORMAT_UNDEFINED;
    VkExtent2D swap_extent{};
    VkSwapchainKHR swapchain = VK_NULL_HANDLE;
    std::vector<VkImage> swap_images;
    std::vector<VkImageView> swap_views;
    VkImage depth_image = VK_NULL_HANDLE;
    VkDeviceMemory depth_memory = VK_NULL_HANDLE;
    VkImageView depth_view = VK_NULL_HANDLE;
    VkRenderPass renderpass = VK_NULL_HANDLE;
    std::vector<VkFramebuffer> framebuffers;
    VkCommandPool command_pool = VK_NULL_HANDLE;
    std::vector<VkCommandBuffer> command_buffers;
    std::vector<VkSemaphore> acquire_semaphores;
    std::vector<VkSemaphore> render_semaphores;
    std::vector<VkFence> fences;
    VkDescriptorSetLayout descriptor_layout = VK_NULL_HANDLE;
    VkDescriptorPool descriptor_pool = VK_NULL_HANDLE;
    std::vector<VkDescriptorSet> descriptor_sets;
    std::vector<GpuBuffer> uniform_buffers;
    std::vector<void*> uniform_mapped;
    VkPipelineLayout pipeline_layout = VK_NULL_HANDLE;
    VkPipeline pipeline_opaque = VK_NULL_HANDLE;
    VkPipeline pipeline_translucent = VK_NULL_HANDLE;
    VkSampler atlas_sampler = VK_NULL_HANDLE;
    VkImage atlas_image = VK_NULL_HANDLE;
    VkDeviceMemory atlas_memory = VK_NULL_HANDLE;
    VkImageView atlas_view = VK_NULL_HANDLE;
    size_t current_frame = 0;

    bool has_surface() const { return surface != VK_NULL_HANDLE; }
};

namespace {

constexpr uint32_t kFramesInFlight = 2;

uint32_t find_memory_type(VkPhysicalDevice physical, uint32_t type_filter,
                          VkMemoryPropertyFlags wanted, VkPhysicalDeviceMemoryProperties& props) {
    vkGetPhysicalDeviceMemoryProperties(physical, &props);
    for (uint32_t i = 0; i < props.memoryTypeCount; ++i) {
        if ((type_filter & (1u << i)) && (props.memoryTypes[i].propertyFlags & wanted) == wanted)
            return i;
    }
    throw std::runtime_error("no suitable Vulkan memory type");
}

GpuBuffer create_device_buffer(VkDevice device, VkPhysicalDevice physical, size_t bytes,
                               VkBufferUsageFlags usage, VkMemoryPropertyFlags props) {
    GpuBuffer out;
    out.size = bytes;
    VkBufferCreateInfo info{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    info.size = bytes;
    info.usage = usage;
    info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    if (vkCreateBuffer(device, &info, nullptr, reinterpret_cast<VkBuffer*>(&out.buffer)) !=
        VK_SUCCESS)
        return GpuBuffer{};
    VkMemoryRequirements requirements{};
    vkGetBufferMemoryRequirements(device, reinterpret_cast<VkBuffer>(out.buffer), &requirements);
    VkPhysicalDeviceMemoryProperties mem_props{};
    uint32_t type = find_memory_type(physical, requirements.memoryTypeBits, props, mem_props);
    VkMemoryAllocateInfo alloc{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    alloc.allocationSize = requirements.size;
    alloc.memoryTypeIndex = type;
    if (vkAllocateMemory(device, &alloc, nullptr, reinterpret_cast<VkDeviceMemory*>(&out.memory)) !=
        VK_SUCCESS) {
        vkDestroyBuffer(device, reinterpret_cast<VkBuffer>(out.buffer), nullptr);
        return GpuBuffer{};
    }
    vkBindBufferMemory(device, reinterpret_cast<VkBuffer>(out.buffer),
                       reinterpret_cast<VkDeviceMemory>(out.memory), 0);
    return out;
}

void destroy_device_buffer(VkDevice device, GpuBuffer& buffer) {
    if (!device || !buffer.buffer) return;
    vkDestroyBuffer(device, reinterpret_cast<VkBuffer>(buffer.buffer), nullptr);
    if (buffer.memory)
        vkFreeMemory(device, reinterpret_cast<VkDeviceMemory>(buffer.memory), nullptr);
    buffer = GpuBuffer{};
}

VkShaderModule create_shader(VkDevice device, const std::vector<uint8_t>& spirv) {
    VkShaderModuleCreateInfo info{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
    info.codeSize = spirv.size();
    info.pCode = reinterpret_cast<const uint32_t*>(spirv.data());
    VkShaderModule module = VK_NULL_HANDLE;
    if (vkCreateShaderModule(device, &info, nullptr, &module) != VK_SUCCESS) return VK_NULL_HANDLE;
    return module;
}

VkPipeline create_terrain_pipeline(VkDevice device, VkPipelineLayout layout,
                                   VkRenderPass renderpass, VkShaderModule vert,
                                   VkShaderModule frag, bool blend) {
    VkPipelineShaderStageCreateInfo stages[2]{};
    stages[0].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
    stages[0].module = vert;
    stages[0].pName = "main";
    stages[1].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
    stages[1].module = frag;
    stages[1].pName = "main";

    VkVertexInputBindingDescription binding{};
    binding.binding = 0;
    binding.stride = sizeof(TerrainVertex);
    binding.inputRate = VK_VERTEX_INPUT_RATE_VERTEX;
    VkVertexInputAttributeDescription attrs[6]{};
    attrs[0].location = 0; attrs[0].format = VK_FORMAT_R32G32B32_SFLOAT;
    attrs[0].offset = offsetof(TerrainVertex, x);
    attrs[1].location = 1; attrs[1].format = VK_FORMAT_R32G32_SFLOAT;
    attrs[1].offset = offsetof(TerrainVertex, u);
    attrs[2].location = 2; attrs[2].format = VK_FORMAT_R32G32B32A32_UINT;
    attrs[2].offset = offsetof(TerrainVertex, colour);
    attrs[3].location = 3; attrs[3].format = VK_FORMAT_R16_UINT;
    attrs[3].offset = offsetof(TerrainVertex, sky_light);
    attrs[4].location = 4; attrs[4].format = VK_FORMAT_R16_UINT;
    attrs[4].offset = offsetof(TerrainVertex, block_light);
    attrs[5].location = 5; attrs[5].format = VK_FORMAT_R32_UINT;
    attrs[5].offset = offsetof(TerrainVertex, tile);

    VkPipelineVertexInputStateCreateInfo vertex_input{
        VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
    vertex_input.vertexBindingDescriptionCount = 1;
    vertex_input.pVertexBindingDescriptions = &binding;
    vertex_input.vertexAttributeDescriptionCount = 6;
    vertex_input.pVertexAttributeDescriptions = attrs;

    VkPipelineInputAssemblyStateCreateInfo assembly{
        VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
    assembly.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;

    VkPipelineViewportStateCreateInfo viewport{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
    viewport.viewportCount = 1;
    viewport.scissorCount = 1;

    VkPipelineRasterizationStateCreateInfo raster{
        VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
    raster.polygonMode = VK_POLYGON_MODE_FILL;
    raster.cullMode = VK_CULL_MODE_NONE; // custom geometry is double-checked CPU-side
    raster.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
    raster.lineWidth = 1.0f;

    VkPipelineMultisampleStateCreateInfo multisample{
        VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
    multisample.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;

    VkPipelineDepthStencilStateCreateInfo depth{
        VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
    depth.depthTestEnable = VK_TRUE;
    depth.depthWriteEnable = VK_TRUE;
    depth.depthCompareOp = VK_COMPARE_OP_LESS;
    depth.depthBoundsTestEnable = VK_FALSE;
    depth.stencilTestEnable = VK_FALSE;

    VkPipelineColorBlendAttachmentState blend_attachment{};
    blend_attachment.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT |
                                      VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
    blend_attachment.blendEnable = blend ? VK_TRUE : VK_FALSE;
    if (blend) {
        blend_attachment.srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
        blend_attachment.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
        blend_attachment.colorBlendOp = VK_BLEND_OP_ADD;
        blend_attachment.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
        blend_attachment.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
        blend_attachment.alphaBlendOp = VK_BLEND_OP_ADD;
    }
    VkPipelineColorBlendStateCreateInfo color_blend{
        VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
    color_blend.attachmentCount = 1;
    color_blend.pAttachments = &blend_attachment;

    VkDynamicState dynamic_states[2] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
    VkPipelineDynamicStateCreateInfo dynamic_state{
        VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
    dynamic_state.dynamicStateCount = 2;
    dynamic_state.pDynamicStates = dynamic_states;

    VkGraphicsPipelineCreateInfo info{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
    info.stageCount = 2;
    info.pStages = stages;
    info.pVertexInputState = &vertex_input;
    info.pInputAssemblyState = &assembly;
    info.pViewportState = &viewport;
    info.pRasterizationState = &raster;
    info.pMultisampleState = &multisample;
    info.pDepthStencilState = &depth;
    info.pColorBlendState = &color_blend;
    info.pDynamicState = &dynamic_state;
    info.layout = layout;
    info.renderPass = renderpass;
    info.subpass = 0;

    VkPipeline pipeline = VK_NULL_HANDLE;
    if (vkCreateGraphicsPipelines(device, VK_NULL_HANDLE, 1, &info, nullptr, &pipeline) !=
        VK_SUCCESS)
        return VK_NULL_HANDLE;
    return pipeline;
}

void copy_buffer_to_image(VkDevice device, VkQueue queue, VkCommandPool pool,
                          VkBuffer buffer, VkImage image, uint32_t width, uint32_t height) {
    VkCommandBuffer cmd = VK_NULL_HANDLE;
    VkCommandBufferAllocateInfo alloc{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
    alloc.commandPool = pool;
    alloc.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    alloc.commandBufferCount = 1;
    vkAllocateCommandBuffers(device, &alloc, &cmd);
    VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    vkBeginCommandBuffer(cmd, &begin);

    VkBufferImageCopy region{};
    region.bufferOffset = 0;
    region.bufferRowLength = 0;
    region.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    region.imageSubresource.mipLevel = 0;
    region.imageSubresource.baseArrayLayer = 0;
    region.imageSubresource.layerCount = 1;
    region.imageExtent = {width, height, 1};
    vkCmdCopyBufferToImage(cmd, buffer, image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);
    vkEndCommandBuffer(cmd);
    VkSubmitInfo submit{VK_STRUCTURE_TYPE_SUBMIT_INFO};
    submit.commandBufferCount = 1;
    submit.pCommandBuffers = &cmd;
    vkQueueSubmit(queue, 1, &submit, VK_NULL_HANDLE);
    vkQueueWaitIdle(queue);
    vkFreeCommandBuffers(device, pool, 1, &cmd);
}

} // namespace

VulkanContext::~VulkanContext() { shutdown(); }

bool VulkanContext::init(void* surface, bool enable_validation) {
    impl_ = new Impl();
    implemented_ = true;
    Impl& impl = *impl_;
    impl.surface = reinterpret_cast<VkSurfaceKHR>(surface);

    VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO};
    app.pApplicationName = "Obsidian";
    app.applicationVersion = VK_MAKE_VERSION(0, 1, 0);
    app.pEngineName = "Obsidian Engine";
    app.engineVersion = VK_MAKE_VERSION(0, 1, 0);
    app.apiVersion = VK_API_VERSION_1_0;

    std::vector<const char*> instance_extensions;
    std::vector<const char*> validation_layers;
    if (enable_validation) validation_layers.push_back("VK_LAYER_KHRONOS_validation");
#if defined(VK_USE_PLATFORM_WIN32_KHR)
    instance_extensions.push_back(VK_KHR_SURFACE_EXTENSION_NAME);
    instance_extensions.push_back(VK_KHR_WIN32_SURFACE_EXTENSION_NAME);
#elif defined(VK_USE_PLATFORM_ANDROID_KHR)
    instance_extensions.push_back(VK_KHR_SURFACE_EXTENSION_NAME);
    instance_extensions.push_back(VK_KHR_ANDROID_SURFACE_EXTENSION_NAME);
#else
    instance_extensions.push_back(VK_KHR_SURFACE_EXTENSION_NAME);
#if defined(VK_USE_PLATFORM_XLIB_KHR)
    instance_extensions.push_back(VK_KHR_XLIB_SURFACE_EXTENSION_NAME);
#elif defined(VK_USE_PLATFORM_WAYLAND_KHR)
    instance_extensions.push_back(VK_KHR_WAYLAND_SURFACE_EXTENSION_NAME);
#elif defined(VK_USE_PLATFORM_XCB_KHR)
    instance_extensions.push_back(VK_KHR_XCB_SURFACE_EXTENSION_NAME);
#endif
#endif

    VkInstanceCreateInfo create_info{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
    create_info.pApplicationInfo = &app;
    create_info.enabledExtensionCount = static_cast<uint32_t>(instance_extensions.size());
    create_info.ppEnabledExtensionNames = instance_extensions.data();
    create_info.enabledLayerCount = static_cast<uint32_t>(validation_layers.size());
    create_info.ppEnabledLayerNames = validation_layers.data();
    if (vkCreateInstance(&create_info, nullptr, &impl.instance) != VK_SUCCESS) {
        unavailable_reason_ = "vkCreateInstance failed (no Vulkan loader/driver?)";
        LOG_ERROR("vulkan: " + unavailable_reason_);
        return false;
    }

    uint32_t device_count = 0;
    vkEnumeratePhysicalDevices(impl.instance, &device_count, nullptr);
    if (device_count == 0) {
        unavailable_reason_ = "no Vulkan physical devices";
        LOG_ERROR("vulkan: " + unavailable_reason_);
        return false;
    }
    std::vector<VkPhysicalDevice> devices(device_count);
    vkEnumeratePhysicalDevices(impl.instance, &device_count, devices.data());

    // Score devices: discrete > integrated > virtual/cpu; require
    // graphics+present queues (or separate families) and swapchain ext.
    int best_score = -1;
    for (VkPhysicalDevice candidate : devices) {
        VkPhysicalDeviceProperties props{};
        vkGetPhysicalDeviceProperties(candidate, &props);
        uint32_t ext_count = 0;
        vkEnumerateDeviceExtensionProperties(candidate, nullptr, &ext_count, nullptr);
        std::vector<VkExtensionProperties> exts(ext_count);
        vkEnumerateDeviceExtensionProperties(candidate, nullptr, &ext_count, exts.data());
        bool swapchain_ext = false;
        for (const auto& e : exts)
            if (std::strcmp(e.extensionName, VK_KHR_SWAPCHAIN_EXTENSION_NAME) == 0)
                swapchain_ext = true;
        if (!swapchain_ext) continue;
        uint32_t queue_count = 0;
        vkGetPhysicalDeviceQueueFamilyProperties(candidate, &queue_count, nullptr);
        std::vector<VkQueueFamilyProperties> queues(queue_count);
        vkGetPhysicalDeviceQueueFamilyProperties(candidate, &queue_count, queues.data());
        uint32_t graphics = UINT32_MAX, present = UINT32_MAX;
        for (uint32_t i = 0; i < queue_count; ++i) {
            if (queues[i].queueFlags & VK_QUEUE_GRAPHICS_BIT) graphics = i;
            if (impl.has_surface()) {
                VkBool32 supports = VK_FALSE;
                vkGetPhysicalDeviceSurfaceSupportKHR(candidate, i, impl.surface, &supports);
                if (supports) present = i;
            }
        }
        if (graphics == UINT32_MAX) continue;
        if (impl.has_surface() && present == UINT32_MAX) continue;
        int score = 0;
        if (props.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU) score += 400;
        else if (props.deviceType == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU) score += 200;
        else if (props.deviceType == VK_PHYSICAL_DEVICE_TYPE_VIRTUAL_GPU) score += 100;
        if (graphics == present) score += 10;
        if (score > best_score) {
            best_score = score;
            impl.physical = candidate;
            impl.graphics_family = graphics;
            impl.present_family = impl.has_surface() ? present : graphics;
        }
    }
    if (impl.physical == VK_NULL_HANDLE) {
        unavailable_reason_ = "no suitable Vulkan physical device";
        LOG_ERROR("vulkan: " + unavailable_reason_);
        return false;
    }

    float priority = 1.0f;
    std::vector<VkDeviceQueueCreateInfo> queue_infos;
    VkDeviceQueueCreateInfo graphics_info{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
    graphics_info.queueFamilyIndex = impl.graphics_family;
    graphics_info.queueCount = 1;
    graphics_info.pQueuePriorities = &priority;
    queue_infos.push_back(graphics_info);
    if (impl.present_family != impl.graphics_family) {
        VkDeviceQueueCreateInfo present_info{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
        present_info.queueFamilyIndex = impl.present_family;
        present_info.queueCount = 1;
        present_info.pQueuePriorities = &priority;
        queue_infos.push_back(present_info);
    }
    const char* device_extensions[] = {VK_KHR_SWAPCHAIN_EXTENSION_NAME};
    VkDeviceCreateInfo device_info{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
    device_info.queueCreateInfoCount = static_cast<uint32_t>(queue_infos.size());
    device_info.pQueueCreateInfos = queue_infos.data();
    device_info.enabledExtensionCount = 1;
    device_info.ppEnabledExtensionNames = device_extensions;
    if (vkCreateDevice(impl.physical, &device_info, nullptr, &impl.device) != VK_SUCCESS) {
        unavailable_reason_ = "vkCreateDevice failed";
        LOG_ERROR("vulkan: " + unavailable_reason_);
        return false;
    }
    vkGetDeviceQueue(impl.device, impl.graphics_family, 0, &impl.graphics_queue);
    vkGetDeviceQueue(impl.device, impl.present_family, 0, &impl.present_queue);

    // Command pool + buffers.
    VkCommandPoolCreateInfo pool_info{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
    pool_info.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    pool_info.queueFamilyIndex = impl.graphics_family;
    if (vkCreateCommandPool(impl.device, &pool_info, nullptr, &impl.command_pool) != VK_SUCCESS)
        return false;
    impl.command_buffers.assign(kFramesInFlight, VK_NULL_HANDLE);
    VkCommandBufferAllocateInfo alloc{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
    alloc.commandPool = impl.command_pool;
    alloc.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    alloc.commandBufferCount = kFramesInFlight;
    vkAllocateCommandBuffers(impl.device, &alloc, impl.command_buffers.data());

    // Sync primitives.
    impl.acquire_semaphores.assign(kFramesInFlight, VK_NULL_HANDLE);
    impl.render_semaphores.assign(kFramesInFlight, VK_NULL_HANDLE);
    impl.fences.assign(kFramesInFlight, VK_NULL_HANDLE);
    VkSemaphoreCreateInfo sem_info{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
    VkFenceCreateInfo fence_info{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
    fence_info.flags = VK_FENCE_CREATE_SIGNALED_BIT;
    for (uint32_t i = 0; i < kFramesInFlight; ++i) {
        vkCreateSemaphore(impl.device, &sem_info, nullptr, &impl.acquire_semaphores[i]);
        vkCreateSemaphore(impl.device, &sem_info, nullptr, &impl.render_semaphores[i]);
        vkCreateFence(impl.device, &fence_info, nullptr, &impl.fences[i]);
    }

    // Descriptor layout: UBO (vertex) + atlas sampler (fragment).
    VkDescriptorSetLayoutBinding bindings[2]{};
    bindings[0].binding = 0;
    bindings[0].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
    bindings[0].descriptorCount = 1;
    bindings[0].stageFlags = VK_SHADER_STAGE_VERTEX_BIT;
    bindings[1].binding = 1;
    bindings[1].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    bindings[1].descriptorCount = 1;
    bindings[1].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
    VkDescriptorSetLayoutCreateInfo layout_info{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    layout_info.bindingCount = 2;
    layout_info.pBindings = bindings;
    vkCreateDescriptorSetLayout(impl.device, &layout_info, nullptr, &impl.descriptor_layout);

    VkDescriptorPoolSize pool_sizes[2]{};
    pool_sizes[0].type = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
    pool_sizes[0].descriptorCount = kFramesInFlight;
    pool_sizes[1].type = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    pool_sizes[1].descriptorCount = kFramesInFlight;
    VkDescriptorPoolCreateInfo pool_create{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
    pool_create.poolSizeCount = 2;
    pool_create.pPoolSizes = pool_sizes;
    pool_create.maxSets = kFramesInFlight;
    vkCreateDescriptorPool(impl.device, &pool_create, nullptr, &impl.descriptor_pool);
    impl.descriptor_sets.assign(kFramesInFlight, VK_NULL_HANDLE);
    VkDescriptorSetLayout layouts[kFramesInFlight];
    for (auto& l : layouts) l = impl.descriptor_layout;
    VkDescriptorSetAllocateInfo set_alloc{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
    set_alloc.descriptorPool = impl.descriptor_pool;
    set_alloc.descriptorSetCount = kFramesInFlight;
    set_alloc.pSetLayouts = layouts;
    vkAllocateDescriptorSets(impl.device, &set_alloc, impl.descriptor_sets.data());

    // Sampler + 1x1 white texture so the pipeline is valid before an atlas uploads.
    VkSamplerCreateInfo sampler_info{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
    sampler_info.magFilter = VK_FILTER_NEAREST;
    sampler_info.minFilter = VK_FILTER_NEAREST;
    sampler_info.addressModeU = sampler_info.addressModeV = sampler_info.addressModeW =
        VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    sampler_info.maxAnisotropy = 1.0f;
    vkCreateSampler(impl.device, &sampler_info, nullptr, &impl.atlas_sampler);

    // Per-frame uniform buffers (host-visible, persistently mapped).
    impl.uniform_buffers.assign(kFramesInFlight, GpuBuffer{});
    impl.uniform_mapped.assign(kFramesInFlight, nullptr);
    for (uint32_t i = 0; i < kFramesInFlight; ++i) {
        impl.uniform_buffers[i] = create_device_buffer(
            impl.device, impl.physical, sizeof(FrameUniforms), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,
            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
        vkMapMemory(impl.device, reinterpret_cast<VkDeviceMemory>(impl.uniform_buffers[i].memory),
                    0, sizeof(FrameUniforms), 0,
                    reinterpret_cast<void**>(&impl.uniform_mapped[i]));
    }

    // Pipeline layout.
    VkPipelineLayoutCreateInfo pipeline_layout_info{
        VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    pipeline_layout_info.setLayoutCount = 1;
    pipeline_layout_info.pSetLayouts = &impl.descriptor_layout;
    vkCreatePipelineLayout(impl.device, &pipeline_layout_info, nullptr, &impl.pipeline_layout);

    VkPhysicalDeviceProperties props{};
    vkGetPhysicalDeviceProperties(impl.physical, &props);
    LOG_INFO(std::string("vulkan: device=") + props.deviceName +
             " api=" + std::to_string(VK_VERSION_MAJOR(props.apiVersion)) + "." +
             std::to_string(VK_VERSION_MINOR(props.apiVersion)));
    return true;
}

void VulkanContext::shutdown() {
    if (!impl_) return;
    Impl& impl = *impl_;
    if (impl.device) vkDeviceWaitIdle(impl.device);
    destroy_swapchain();
    if (impl.pipeline_opaque) vkDestroyPipeline(impl.device, impl.pipeline_opaque, nullptr);
    if (impl.pipeline_translucent)
        vkDestroyPipeline(impl.device, impl.pipeline_translucent, nullptr);
    if (impl.pipeline_layout) vkDestroyPipelineLayout(impl.device, impl.pipeline_layout, nullptr);
    for (uint32_t i = 0; i < kFramesInFlight; ++i) {
        if (impl.uniform_mapped[i] && impl.uniform_buffers[i].buffer) {
            vkUnmapMemory(impl.device,
                          reinterpret_cast<VkDeviceMemory>(impl.uniform_buffers[i].memory));
            impl.uniform_mapped[i] = nullptr;
        }
        destroy_device_buffer(impl.device, impl.uniform_buffers[i]);
        if (impl.acquire_semaphores.size() > i && impl.acquire_semaphores[i])
            vkDestroySemaphore(impl.device, impl.acquire_semaphores[i], nullptr);
        if (impl.render_semaphores.size() > i && impl.render_semaphores[i])
            vkDestroySemaphore(impl.device, impl.render_semaphores[i], nullptr);
        if (impl.fences.size() > i && impl.fences[i])
            vkDestroyFence(impl.device, impl.fences[i], nullptr);
    }
    if (impl.descriptor_pool) vkDestroyDescriptorPool(impl.device, impl.descriptor_pool, nullptr);
    if (impl.descriptor_layout)
        vkDestroyDescriptorSetLayout(impl.device, impl.descriptor_layout, nullptr);
    if (impl.atlas_sampler) vkDestroySampler(impl.device, impl.atlas_sampler, nullptr);
    if (impl.atlas_view) vkDestroyImageView(impl.device, impl.atlas_view, nullptr);
    if (impl.atlas_image) vkDestroyImage(impl.device, impl.atlas_image, nullptr);
    if (impl.atlas_memory) vkFreeMemory(impl.device, impl.atlas_memory, nullptr);
    if (impl.command_pool) vkDestroyCommandPool(impl.device, impl.command_pool, nullptr);
    if (impl.renderpass) vkDestroyRenderPass(impl.device, impl.renderpass, nullptr);
    if (impl.device) vkDestroyDevice(impl.device, nullptr);
    if (impl.surface) vkDestroySurfaceKHR(impl.instance, impl.surface, nullptr);
    if (impl.instance) vkDestroyInstance(impl.instance, nullptr);
    delete impl_;
    impl_ = nullptr;
    implemented_ = false;
    pipeline_ready_ = false;
}

bool VulkanContext::create_swapchain(uint32_t width, uint32_t height) {
    if (!impl_ || !impl_->has_surface() || width == 0 || height == 0) return false;
    Impl& impl = *impl_;
    if (impl.device) vkDeviceWaitIdle(impl.device);
    destroy_swapchain();

    VkSurfaceCapabilitiesKHR capabilities{};
    vkGetPhysicalDeviceSurfaceCapabilitiesKHR(impl.physical, impl.surface, &capabilities);
    uint32_t format_count = 0;
    vkGetPhysicalDeviceSurfaceFormatsKHR(impl.physical, impl.surface, &format_count, nullptr);
    std::vector<VkSurfaceFormatKHR> formats(format_count);
    vkGetPhysicalDeviceSurfaceFormatsKHR(impl.physical, impl.surface, &format_count, formats.data());
    VkSurfaceFormatKHR chosen = formats.empty() ? VkSurfaceFormatKHR{VK_FORMAT_R8G8B8A8_SRGB,
                                                                      VK_COLOR_SPACE_SRGB_NONLINEAR_KHR}
                                                : formats[0];
    for (const auto& f : formats) {
        if (f.format == VK_FORMAT_B8G8R8A8_SRGB || f.format == VK_FORMAT_R8G8B8A8_SRGB) {
            chosen = f;
            break;
        }
    }
    impl.colour_format = chosen.format;
    uint32_t mode_count = 0;
    vkGetPhysicalDeviceSurfacePresentModesKHR(impl.physical, impl.surface, &mode_count, nullptr);
    std::vector<VkPresentModeKHR> modes(mode_count);
    vkGetPhysicalDeviceSurfacePresentModesKHR(impl.physical, impl.surface, &mode_count,
                                              modes.data());
    VkPresentModeKHR present_mode = VK_PRESENT_MODE_FIFO_KHR;
    for (auto m : modes)
        if (m == VK_PRESENT_MODE_MAILBOX_KHR) present_mode = m;

    VkExtent2D extent{width, height};
    if (capabilities.currentExtent.width != UINT32_MAX) extent = capabilities.currentExtent;
    else {
        extent.width = std::max(capabilities.minImageExtent.width,
                                std::min(capabilities.maxImageExtent.width, width));
        extent.height = std::max(capabilities.minImageExtent.height,
                                 std::min(capabilities.maxImageExtent.height, height));
    }
    impl.swap_extent = extent;
    uint32_t image_count = capabilities.minImageCount + 1;
    if (capabilities.maxImageCount > 0) image_count = std::min(image_count, capabilities.maxImageCount);

    VkSwapchainCreateInfoKHR swap_info{VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR};
    swap_info.surface = impl.surface;
    swap_info.minImageCount = image_count;
    swap_info.imageFormat = chosen.format;
    swap_info.imageColorSpace = chosen.colorSpace;
    swap_info.imageExtent = extent;
    swap_info.imageArrayLayers = 1;
    swap_info.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
    swap_info.imageSharingMode = impl.graphics_family == impl.present_family
                                     ? VK_SHARING_MODE_EXCLUSIVE
                                     : VK_SHARING_MODE_CONCURRENT;
    if (swap_info.imageSharingMode == VK_SHARING_MODE_CONCURRENT) {
        uint32_t families[2] = {impl.graphics_family, impl.present_family};
        swap_info.queueFamilyIndexCount = 2;
        swap_info.pQueueFamilyIndices = families;
    }
    swap_info.preTransform = capabilities.currentTransform;
    swap_info.compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
    swap_info.presentMode = present_mode;
    swap_info.clipped = VK_TRUE;
    if (vkCreateSwapchainKHR(impl.device, &swap_info, nullptr, &impl.swapchain) != VK_SUCCESS) {
        LOG_ERROR("vulkan: vkCreateSwapchainKHR failed");
        return false;
    }
    vkGetSwapchainImagesKHR(impl.device, impl.swapchain, &image_count, nullptr);
    impl.swap_images.assign(image_count, VK_NULL_HANDLE);
    vkGetSwapchainImagesKHR(impl.device, impl.swapchain, &image_count, impl.swap_images.data());
    impl.swap_views.assign(image_count, VK_NULL_HANDLE);
    for (uint32_t i = 0; i < image_count; ++i) {
        VkImageViewCreateInfo view_info{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
        view_info.image = impl.swap_images[i];
        view_info.viewType = VK_IMAGE_VIEW_TYPE_2D;
        view_info.format = impl.colour_format;
        view_info.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        view_info.subresourceRange.levelCount = 1;
        view_info.subresourceRange.layerCount = 1;
        vkCreateImageView(impl.device, &view_info, nullptr, &impl.swap_views[i]);
    }
    swapchain_views_ = image_count;

    // Depth image.
    VkImageCreateInfo depth_info{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    depth_info.imageType = VK_IMAGE_TYPE_2D;
    depth_info.format = VK_FORMAT_D32_SFLOAT;
    depth_info.extent = {extent.width, extent.height, 1};
    depth_info.mipLevels = 1;
    depth_info.arrayLayers = 1;
    depth_info.samples = VK_SAMPLE_COUNT_1_BIT;
    depth_info.tiling = VK_IMAGE_TILING_OPTIMAL;
    depth_info.usage = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT;
    vkCreateImage(impl.device, &depth_info, nullptr, &impl.depth_image);
    VkMemoryRequirements depth_req{};
    vkGetImageMemoryRequirements(impl.device, impl.depth_image, &depth_req);
    VkPhysicalDeviceMemoryProperties mem_props{};
    uint32_t depth_type =
        find_memory_type(impl.physical, depth_req.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, mem_props);
    VkMemoryAllocateInfo depth_alloc{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    depth_alloc.allocationSize = depth_req.size;
    depth_alloc.memoryTypeIndex = depth_type;
    vkAllocateMemory(impl.device, &depth_alloc, nullptr, &impl.depth_memory);
    vkBindImageMemory(impl.device, impl.depth_image, impl.depth_memory, 0);
    VkImageViewCreateInfo depth_view_info{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
    depth_view_info.image = impl.depth_image;
    depth_view_info.viewType = VK_IMAGE_VIEW_TYPE_2D;
    depth_view_info.format = VK_FORMAT_D32_SFLOAT;
    depth_view_info.subresourceRange.aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT;
    depth_view_info.subresourceRange.levelCount = 1;
    depth_view_info.subresourceRange.layerCount = 1;
    vkCreateImageView(impl.device, &depth_view_info, nullptr, &impl.depth_view);

    // Renderpass.
    if (!impl.renderpass) {
        VkAttachmentDescription attachments[2]{};
        attachments[0].format = impl.colour_format;
        attachments[0].samples = VK_SAMPLE_COUNT_1_BIT;
        attachments[0].loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
        attachments[0].storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        attachments[0].initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        attachments[0].finalLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
        attachments[1].format = VK_FORMAT_D32_SFLOAT;
        attachments[1].samples = VK_SAMPLE_COUNT_1_BIT;
        attachments[1].loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
        attachments[1].storeOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        attachments[1].initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        attachments[1].finalLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
        VkAttachmentReference colour_ref{0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
        VkAttachmentReference depth_ref{1, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL};
        VkSubpassDescription subpass{};
        subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
        subpass.colorAttachmentCount = 1;
        subpass.pColorAttachments = &colour_ref;
        subpass.pDepthStencilAttachment = &depth_ref;
        VkSubpassDependency dependency{};
        dependency.srcSubpass = VK_SUBPASS_EXTERNAL;
        dependency.dstSubpass = 0;
        dependency.srcStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT |
                                  VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT;
        dependency.dstStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT |
                                  VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT;
        dependency.dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT |
                                   VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
        VkRenderPassCreateInfo renderpass_info{VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO};
        renderpass_info.attachmentCount = 2;
        renderpass_info.pAttachments = attachments;
        renderpass_info.subpassCount = 1;
        renderpass_info.pSubpasses = &subpass;
        renderpass_info.dependencyCount = 1;
        renderpass_info.pDependencies = &dependency;
        vkCreateRenderPass(impl.device, &renderpass_info, nullptr, &impl.renderpass);
    }

    // Framebuffers.
    impl.framebuffers.assign(image_count, VK_NULL_HANDLE);
    for (uint32_t i = 0; i < image_count; ++i) {
        VkImageView views[2] = {impl.swap_views[i], impl.depth_view};
        VkFramebufferCreateInfo fb_info{VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO};
        fb_info.renderPass = impl.renderpass;
        fb_info.attachmentCount = 2;
        fb_info.pAttachments = views;
        fb_info.width = extent.width;
        fb_info.height = extent.height;
        fb_info.layers = 1;
        vkCreateFramebuffer(impl.device, &fb_info, nullptr, &impl.framebuffers[i]);
    }
    LOG_INFO("vulkan: swapchain " + std::to_string(extent.width) + "x" +
             std::to_string(extent.height) + " images=" + std::to_string(image_count));
    return true;
}

void VulkanContext::destroy_swapchain() {
    if (!impl_) return;
    Impl& impl = *impl_;
    if (!impl.device) return;
    for (auto fb : impl.framebuffers)
        if (fb) vkDestroyFramebuffer(impl.device, fb, nullptr);
    impl.framebuffers.clear();
    for (auto view : impl.swap_views)
        if (view) vkDestroyImageView(impl.device, view, nullptr);
    impl.swap_views.clear();
    impl.swap_images.clear();
    if (impl.depth_view) { vkDestroyImageView(impl.device, impl.depth_view, nullptr); impl.depth_view = VK_NULL_HANDLE; }
    if (impl.depth_image) { vkDestroyImage(impl.device, impl.depth_image, nullptr); impl.depth_image = VK_NULL_HANDLE; }
    if (impl.depth_memory) { vkFreeMemory(impl.device, impl.depth_memory, nullptr); impl.depth_memory = VK_NULL_HANDLE; }
    if (impl.swapchain) { vkDestroySwapchainKHR(impl.device, impl.swapchain, nullptr); impl.swapchain = VK_NULL_HANDLE; }
    swapchain_views_ = 0;
}

bool VulkanContext::load_shaders(const std::vector<uint8_t>& vertex_spirv,
                                 const std::vector<uint8_t>& fragment_spirv) {
    if (!impl_ || !impl_->device || !impl_->renderpass) {
        // Renderpass is created with the swapchain; if there is no surface
        // we still cannot build pipelines. Report honestly.
        if (!impl_ || !impl_->renderpass) {
            unavailable_reason_ = "shaders require a swapchain renderpass first";
            LOG_WARN("vulkan: " + unavailable_reason_);
            return false;
        }
    }
    Impl& impl = *impl_;
    VkShaderModule vert = create_shader(impl.device, vertex_spirv);
    VkShaderModule frag = create_shader(impl.device, fragment_spirv);
    if (!vert || !frag) {
        LOG_ERROR("vulkan: shader module creation failed (invalid SPIR-V?)");
        if (vert) vkDestroyShaderModule(impl.device, vert, nullptr);
        if (frag) vkDestroyShaderModule(impl.device, frag, nullptr);
        return false;
    }
    impl.pipeline_opaque =
        create_terrain_pipeline(impl.device, impl.pipeline_layout, impl.renderpass, vert, frag, false);
    impl.pipeline_translucent =
        create_terrain_pipeline(impl.device, impl.pipeline_layout, impl.renderpass, vert, frag, true);
    vkDestroyShaderModule(impl.device, vert, nullptr);
    vkDestroyShaderModule(impl.device, frag, nullptr);
    pipeline_ready_ = impl.pipeline_opaque != VK_NULL_HANDLE;
    if (!pipeline_ready_) LOG_ERROR("vulkan: terrain pipeline creation failed");
    return pipeline_ready_;
}

bool VulkanContext::upload_atlas_texture(const uint8_t* rgba, uint32_t width, uint32_t height) {
    if (!impl_ || !impl_->device || !rgba || width == 0 || height == 0) return false;
    Impl& impl = *impl_;
    if (impl.atlas_image) {
        vkDestroyImageView(impl.device, impl.atlas_view, nullptr);
        vkDestroyImage(impl.device, impl.atlas_image, nullptr);
        vkFreeMemory(impl.device, impl.atlas_memory, nullptr);
        impl.atlas_image = VK_NULL_HANDLE;
        impl.atlas_view = VK_NULL_HANDLE;
        impl.atlas_memory = VK_NULL_HANDLE;
    }
    VkDeviceSize image_size = static_cast<VkDeviceSize>(width) * height * 4;
    GpuBuffer staging = create_device_buffer(impl.device, impl.physical, image_size,
                                             VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                                             VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
                                                 VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    if (!staging.buffer) return false;
    void* mapped = nullptr;
    vkMapMemory(impl.device, reinterpret_cast<VkDeviceMemory>(staging.memory), 0, image_size, 0,
                &mapped);
    std::memcpy(mapped, rgba, static_cast<size_t>(image_size));
    vkUnmapMemory(impl.device, reinterpret_cast<VkDeviceMemory>(staging.memory));

    VkImageCreateInfo image_info{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    image_info.imageType = VK_IMAGE_TYPE_2D;
    image_info.format = VK_FORMAT_R8G8B8A8_SRGB;
    image_info.extent = {width, height, 1};
    image_info.mipLevels = 1;
    image_info.arrayLayers = 1;
    image_info.samples = VK_SAMPLE_COUNT_1_BIT;
    image_info.tiling = VK_IMAGE_TILING_OPTIMAL;
    image_info.usage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
    image_info.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    if (vkCreateImage(impl.device, &image_info, nullptr, &impl.atlas_image) != VK_SUCCESS) {
        destroy_device_buffer(impl.device, staging);
        return false;
    }
    VkMemoryRequirements req{};
    vkGetImageMemoryRequirements(impl.device, impl.atlas_image, &req);
    VkPhysicalDeviceMemoryProperties mem_props{};
    uint32_t type =
        find_memory_type(impl.physical, req.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, mem_props);
    VkMemoryAllocateInfo alloc{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    alloc.allocationSize = req.size;
    alloc.memoryTypeIndex = type;
    vkAllocateMemory(impl.device, &alloc, nullptr, &impl.atlas_memory);
    vkBindImageMemory(impl.device, impl.atlas_image, impl.atlas_memory, 0);

    // Transition to TRANSFER_DST, copy, transition to SHADER_READ_ONLY.
    VkCommandBuffer cmd = VK_NULL_HANDLE;
    VkCommandBufferAllocateInfo cmd_alloc{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
    cmd_alloc.commandPool = impl.command_pool;
    cmd_alloc.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    cmd_alloc.commandBufferCount = 1;
    vkAllocateCommandBuffers(impl.device, &cmd_alloc, &cmd);
    VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    vkBeginCommandBuffer(cmd, &begin);
    VkImageMemoryBarrier barrier{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
    barrier.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    barrier.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.image = impl.atlas_image;
    barrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    barrier.subresourceRange.levelCount = 1;
    barrier.subresourceRange.layerCount = 1;
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0,
                         0, nullptr, 0, nullptr, 1, &barrier);
    VkBufferImageCopy region{};
    region.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    region.imageSubresource.layerCount = 1;
    region.imageExtent = {width, height, 1};
    vkCmdCopyBufferToImage(cmd, reinterpret_cast<VkBuffer>(staging.buffer), impl.atlas_image,
                           VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);
    barrier.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    barrier.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT,
                         VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, 0, 0, nullptr, 0, nullptr, 1,
                         &barrier);
    vkEndCommandBuffer(cmd);
    VkSubmitInfo submit{VK_STRUCTURE_TYPE_SUBMIT_INFO};
    submit.commandBufferCount = 1;
    submit.pCommandBuffers = &cmd;
    vkQueueSubmit(impl.graphics_queue, 1, &submit, VK_NULL_HANDLE);
    vkQueueWaitIdle(impl.graphics_queue);
    vkFreeCommandBuffers(impl.device, impl.command_pool, 1, &cmd);
    destroy_device_buffer(impl.device, staging);

    VkImageViewCreateInfo view_info{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
    view_info.image = impl.atlas_image;
    view_info.viewType = VK_IMAGE_VIEW_TYPE_2D;
    view_info.format = VK_FORMAT_R8G8B8A8_SRGB;
    view_info.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    view_info.subresourceRange.levelCount = 1;
    view_info.subresourceRange.layerCount = 1;
    vkCreateImageView(impl.device, &view_info, nullptr, &impl.atlas_view);

    // Bind into every descriptor set.
    for (uint32_t i = 0; i < kFramesInFlight; ++i) {
        VkDescriptorImageInfo image_descriptor{};
        image_descriptor.sampler = impl.atlas_sampler;
        image_descriptor.imageView = impl.atlas_view;
        image_descriptor.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        VkWriteDescriptorSet writes[2]{};
        VkDescriptorBufferInfo buffer_info{};
        buffer_info.buffer = reinterpret_cast<VkBuffer>(impl.uniform_buffers[i].buffer);
        buffer_info.range = sizeof(FrameUniforms);
        writes[0].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        writes[0].dstSet = impl.descriptor_sets[i];
        writes[0].dstBinding = 0;
        writes[0].descriptorCount = 1;
        writes[0].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
        writes[0].pBufferInfo = &buffer_info;
        writes[1].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        writes[1].dstSet = impl.descriptor_sets[i];
        writes[1].dstBinding = 1;
        writes[1].descriptorCount = 1;
        writes[1].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        writes[1].pImageInfo = &image_descriptor;
        vkUpdateDescriptorSets(impl.device, 2, writes, 0, nullptr);
    }
    return true;
}

GpuBuffer VulkanContext::create_buffer(size_t bytes, bool vertex_buffer_usage) const {
    if (!impl_ || !impl_->device) return GpuBuffer{};
    Impl& impl = *impl_;
    return create_device_buffer(impl.device, impl.physical, bytes,
                                vertex_buffer_usage ? VK_BUFFER_USAGE_VERTEX_BUFFER_BIT
                                                    : VK_BUFFER_USAGE_INDEX_BUFFER_BIT,
                                VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
}

void VulkanContext::destroy_buffer(GpuBuffer& buffer) const {
    if (!impl_) return;
    destroy_device_buffer(impl_->device, buffer);
}

bool VulkanContext::upload_mesh(const TerrainVertex* vertices, size_t vertex_count,
                                const uint32_t* indices, size_t index_count, bool translucent,
                                GpuMesh& out) const {
    if (!impl_ || !impl_->device || vertex_count == 0 || index_count == 0) return false;
    Impl& impl = *impl_;
    GpuBuffer vertex_buffer = create_device_buffer(
        impl.device, impl.physical, vertex_count * sizeof(TerrainVertex),
        VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
        VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    GpuBuffer index_buffer = create_device_buffer(
        impl.device, impl.physical, index_count * sizeof(uint32_t),
        VK_BUFFER_USAGE_INDEX_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
        VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    if (!vertex_buffer.buffer || !index_buffer.buffer) return false;

    auto upload = [&](GpuBuffer& target, const void* data, size_t bytes) {
        GpuBuffer staging = create_device_buffer(
            impl.device, impl.physical, bytes, VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
        if (!staging.buffer) return false;
        void* mapped = nullptr;
        vkMapMemory(impl.device, reinterpret_cast<VkDeviceMemory>(staging.memory), 0, bytes, 0,
                    &mapped);
        std::memcpy(mapped, data, bytes);
        vkUnmapMemory(impl.device, reinterpret_cast<VkDeviceMemory>(staging.memory));
        VkCommandBuffer cmd = VK_NULL_HANDLE;
        VkCommandBufferAllocateInfo alloc{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
        alloc.commandPool = impl.command_pool;
        alloc.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        alloc.commandBufferCount = 1;
        vkAllocateCommandBuffers(impl.device, &alloc, &cmd);
        VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
        begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        vkBeginCommandBuffer(cmd, &begin);
        VkBufferCopy copy{};
        copy.size = bytes;
        vkCmdCopyBuffer(cmd, reinterpret_cast<VkBuffer>(staging.buffer),
                        reinterpret_cast<VkBuffer>(target.buffer), 1, &copy);
        vkEndCommandBuffer(cmd);
        VkSubmitInfo submit{VK_STRUCTURE_TYPE_SUBMIT_INFO};
        submit.commandBufferCount = 1;
        submit.pCommandBuffers = &cmd;
        vkQueueSubmit(impl.graphics_queue, 1, &submit, VK_NULL_HANDLE);
        vkQueueWaitIdle(impl.graphics_queue);
        vkFreeCommandBuffers(impl.device, impl.command_pool, 1, &cmd);
        destroy_device_buffer(impl.device, staging);
        return true;
    };

    if (!upload(vertex_buffer, vertices, vertex_count * sizeof(TerrainVertex)) ||
        !upload(index_buffer, indices, index_count * sizeof(uint32_t))) {
        destroy_device_buffer(impl.device, vertex_buffer);
        destroy_device_buffer(impl.device, index_buffer);
        return false;
    }
    out.vertices = vertex_buffer;
    out.indices = index_buffer;
    out.index_count = static_cast<uint32_t>(index_count);
    out.translucent = translucent;
    return true;
}

void VulkanContext::destroy_mesh(GpuMesh& mesh) const {
    if (!impl_) return;
    destroy_device_buffer(impl_->device, mesh.vertices);
    destroy_device_buffer(impl_->device, mesh.indices);
    mesh = GpuMesh{};
}

VulkanContext::FrameResult VulkanContext::draw_frame(
    const FrameUniforms& uniforms, const std::vector<const GpuMesh*>& meshes) {
    if (!impl_ || !impl_->swapchain) return FrameResult::Skipped;
    Impl& impl = *impl_;
    size_t frame = impl.current_frame % kFramesInFlight;
    vkWaitForFences(impl.device, 1, &impl.fences[frame], VK_TRUE, UINT64_MAX);
    uint32_t image_index = 0;
    VkResult acquire = vkAcquireNextImageKHR(impl.device, impl.swapchain, UINT64_MAX,
                                             impl.acquire_semaphores[frame], VK_NULL_HANDLE,
                                             &image_index);
    if (acquire == VK_ERROR_OUT_OF_DATE_KHR) return FrameResult::NeedsResize;
    if (acquire != VK_SUCCESS && acquire != VK_SUBOPTIMAL_KHR) return FrameResult::Skipped;
    vkResetFences(impl.device, 1, &impl.fences[frame]);

    if (impl.uniform_mapped[frame])
        std::memcpy(impl.uniform_mapped[frame], &uniforms, sizeof(FrameUniforms));

    VkCommandBuffer cmd = impl.command_buffers[frame];
    vkResetCommandBuffer(cmd, 0);
    VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    vkBeginCommandBuffer(cmd, &begin);
    VkClearValue clears[2];
    clears[0].color = {{uniforms.fog_colour[0], uniforms.fog_colour[1], uniforms.fog_colour[2],
                        uniforms.fog_colour[3]}};
    clears[1].depthStencil = {1.0f, 0};
    VkRenderPassBeginInfo pass_info{VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO};
    pass_info.renderPass = impl.renderpass;
    pass_info.framebuffer = impl.framebuffers[image_index];
    pass_info.renderArea.offset = {0, 0};
    pass_info.renderArea.extent = impl.swap_extent;
    pass_info.clearValueCount = 2;
    pass_info.pClearValues = clears;
    vkCmdBeginRenderPass(cmd, &pass_info, VK_SUBPASS_CONTENTS_INLINE);

    if (pipeline_ready_) {
        VkViewport viewport{};
        viewport.width = static_cast<float>(impl.swap_extent.width);
        viewport.height = static_cast<float>(impl.swap_extent.height);
        viewport.minDepth = 0.0f;
        viewport.maxDepth = 1.0f;
        vkCmdSetViewport(cmd, 0, 1, &viewport);
        VkRect2D scissor{{0, 0}, impl.swap_extent};
        vkCmdSetScissor(cmd, 0, 1, &scissor);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, impl.pipeline_layout, 0, 1,
                                &impl.descriptor_sets[frame], 0, nullptr);
        VkPipeline current = VK_NULL_HANDLE;
        for (const GpuMesh* mesh : meshes) {
            if (!mesh || !mesh->valid()) continue;
            VkPipeline wanted = mesh->translucent ? impl.pipeline_translucent : impl.pipeline_opaque;
            if (!wanted) continue;
            if (wanted != current) {
                vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, wanted);
                current = wanted;
            }
            VkDeviceSize offset = 0;
            VkBuffer vertex_buffer = reinterpret_cast<VkBuffer>(mesh->vertices.buffer);
            vkCmdBindVertexBuffers(cmd, 0, 1, &vertex_buffer, &offset);
            vkCmdBindIndexBuffer(cmd, reinterpret_cast<VkBuffer>(mesh->indices.buffer), 0,
                                 VK_INDEX_TYPE_UINT32);
            vkCmdDrawIndexed(cmd, mesh->index_count, 1, 0, 0, 0);
        }
    }
    vkCmdEndRenderPass(cmd);
    vkEndCommandBuffer(cmd);

    VkPipelineStageFlags wait_stage = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    VkSubmitInfo submit{VK_STRUCTURE_TYPE_SUBMIT_INFO};
    submit.waitSemaphoreCount = 1;
    submit.pWaitSemaphores = &impl.acquire_semaphores[frame];
    submit.pWaitDstStageMask = &wait_stage;
    submit.commandBufferCount = 1;
    submit.pCommandBuffers = &cmd;
    submit.signalSemaphoreCount = 1;
    submit.pSignalSemaphores = &impl.render_semaphores[frame];
    if (vkQueueSubmit(impl.graphics_queue, 1, &submit, impl.fences[frame]) != VK_SUCCESS)
        return FrameResult::Skipped;

    VkPresentInfoKHR present{VK_STRUCTURE_TYPE_PRESENT_INFO_KHR};
    present.waitSemaphoreCount = 1;
    present.pWaitSemaphores = &impl.render_semaphores[frame];
    present.swapchainCount = 1;
    present.pSwapchains = &impl.swapchain;
    present.pImageIndices = &image_index;
    VkResult presented = vkQueuePresentKHR(impl.present_queue, &present);
    impl.current_frame++;
    if (presented == VK_ERROR_OUT_OF_DATE_KHR || presented == VK_SUBOPTIMAL_KHR)
        return FrameResult::NeedsResize;
    if (presented != VK_SUCCESS) return FrameResult::Skipped;
    return FrameResult::Drawn;
}

} // namespace obsidian

#else // !OBSIDIAN_HAS_VULKAN

namespace obsidian {

VulkanContext::~VulkanContext() { shutdown(); }

bool VulkanContext::init(void*, bool) {
    implemented_ = false;
    unavailable_reason_ =
        "compiled without Vulkan (OBSIDIAN_VULKAN=OFF or SDK not found); "
        "simulation and meshing run headless";
    LOG_WARN("vulkan: " + unavailable_reason_);
    return false;
}

void VulkanContext::shutdown() { impl_ = nullptr; }
bool VulkanContext::create_swapchain(uint32_t, uint32_t) { return false; }
void VulkanContext::destroy_swapchain() {}
bool VulkanContext::load_shaders(const std::vector<uint8_t>&, const std::vector<uint8_t>&) {
    return false;
}
bool VulkanContext::upload_atlas_texture(const uint8_t*, uint32_t, uint32_t) { return false; }
GpuBuffer VulkanContext::create_buffer(size_t, bool) const { return GpuBuffer{}; }
void VulkanContext::destroy_buffer(GpuBuffer&) const {}
bool VulkanContext::upload_mesh(const TerrainVertex*, size_t, const uint32_t*, size_t, bool,
                                GpuMesh&) const {
    return false;
}
void VulkanContext::destroy_mesh(GpuMesh& mesh) const { mesh = GpuMesh{}; }
VulkanContext::FrameResult VulkanContext::draw_frame(const FrameUniforms&,
                                                     const std::vector<const GpuMesh*>&) {
    return FrameResult::Skipped;
}

} // namespace obsidian

#endif
