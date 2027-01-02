#include "platform/video/vulkan/renderer.hpp"
#include "platform/video/vulkan/decoder_output.hpp"
#include "log/log.hpp"

#include "play/stream_settings.hpp"
#include "play/stream_state.hpp"
#include "network/wireguard_manager.hpp"

#include <switch.h>

#include <algorithm>
#include <cstring>
#include <bit>
#include <cmath>
#include <format>
#include <numeric>
#include <ranges>

extern "C"
{
#include <libavutil/pixfmt.h>
#include <libswscale/swscale.h>
}

#include "border_frag.h"
#include "easu_frag.h"
#include "fullscreen_vert.h"
#include "overlay_frag.h"
#include "overlay_vert.h"
#include "pass_frag.h"
#include "rcas_frag.h"
#include "util/text_format.hpp"
#include "video_frag.h"

namespace akira::platform::vulkan
{

VulkanRenderer::PlaneImport::PlaneImport(PlaneLayout layout, TexelPlanes planes, VkDescriptorSet set)
    : m_layout(layout), m_planes(std::move(planes)), m_set(set)
{
}

std::size_t VulkanRenderer::PlaneImport::copyFrom(const void* backing)
{
    if (!m_planes.mapped || !backing)
        return 0;
    armDCacheFlush(const_cast<void*>(backing), m_planes.size);
    std::memcpy(m_planes.mapped, backing, m_planes.size);
    return m_planes.size;
}

VulkanRenderer::ImportCache::ImportCache(std::uint64_t generation, DescriptorPool pool)
    : m_generation(generation), m_pool(std::move(pool))
{
}

VulkanRenderer::PlaneImport* VulkanRenderer::ImportCache::find(std::uint32_t slot)
{
    return m_slots.at(slot).get();
}

VulkanRenderer::PlaneImport& VulkanRenderer::ImportCache::store(std::uint32_t slot,
    std::unique_ptr<PlaneImport> import)
{
    m_slots.at(slot) = std::move(import);
    return *m_slots.at(slot);
}

bool VulkanRenderer::ImportCache::failed(std::uint32_t slot) const
{
    return m_failed.at(slot);
}

void VulkanRenderer::ImportCache::markFailed(std::uint32_t slot)
{
    m_failed.at(slot) = true;
}

VulkanRenderer::RenderTarget::RenderTarget(DeviceMemory memory, Image image, ImageView view, VkExtent2D extent,
    VkDescriptorSet set)
    : m_memory(std::move(memory)), m_image(std::move(image)), m_view(std::move(view)), m_extent(extent), m_set(set)
{
}

VulkanRenderer::FsrState::FsrState(FsrConfig config, DescriptorPool pool, RenderTarget easu,
    std::optional<RenderTarget> rcas)
    : m_config(config), m_pool(std::move(pool)), m_easu(std::move(easu)), m_rcas(std::move(rcas))
{
}

VulkanRenderer::OverlayTarget::OverlayTarget(DescriptorPool pool, std::array<RenderTarget, 2> colors,
    RenderTarget stencil)
    : m_pool(std::move(pool)), m_colors(std::move(colors)), m_stencil(std::move(stencil))
{
}


VulkanRenderer::VulkanRenderer(GpuHost& gpu, play::StreamSettings& stream, const play::StreamState& streamState,
    const network::WireGuardManager& wireGuard, const video::OverlayPalette& palette, DisplayProvider& display)
    : m_gpu(gpu)
    , m_stream(stream)
    , m_stream_state(streamState)
    , m_wire_guard(wireGuard)
    , m_palette(palette)
    , m_display(display)
    , m_colour(stream.colour())
{
}

VulkanRenderer::~VulkanRenderer()
{
    cleanup();
}

bool VulkanRenderer::succeeded(VkResult result, std::string_view what)
{
    if (result == VK_SUCCESS)
        return true;
    log::error("VulkanRenderer: {} failed ({})", what, static_cast<int>(result));
    return false;
}


VkImageAspectFlags VulkanRenderer::stencilAspect(VkFormat format)
{
    return format == VK_FORMAT_S8_UINT ? VK_IMAGE_ASPECT_STENCIL_BIT
                                       : VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT;
}

void VulkanRenderer::imageBarrier(VkCommandBuffer cmd, VkImage image, VkImageAspectFlags aspect,
    VkImageLayout oldLayout, VkImageLayout newLayout, VkPipelineStageFlags2 srcStage, VkAccessFlags2 srcAccess,
    VkPipelineStageFlags2 dstStage, VkAccessFlags2 dstAccess)
{
    const VkImageMemoryBarrier2 barrier{
        .sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2,
        .srcStageMask = srcStage,
        .srcAccessMask = srcAccess,
        .dstStageMask = dstStage,
        .dstAccessMask = dstAccess,
        .oldLayout = oldLayout,
        .newLayout = newLayout,
        .srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
        .dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
        .image = image,
        .subresourceRange = { aspect, 0, 1, 0, 1 },
    };
    const VkDependencyInfo dependency{
        .sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO,
        .imageMemoryBarrierCount = 1,
        .pImageMemoryBarriers = &barrier,
    };
    vkCmdPipelineBarrier2(cmd, &dependency);
}

void VulkanRenderer::setViewport(VkCommandBuffer cmd, VkExtent2D extent)
{
    const VkViewport viewport{
        .x = 0.0f,
        .y = 0.0f,
        .width = static_cast<float>(extent.width),
        .height = static_cast<float>(extent.height),
        .minDepth = 0.0f,
        .maxDepth = 1.0f,
    };
    const VkRect2D scissor{ { 0, 0 }, extent };
    vkCmdSetViewport(cmd, 0, 1, &viewport);
    vkCmdSetScissor(cmd, 0, 1, &scissor);
}

VulkanRenderer::PlaneLayout VulkanRenderer::planeLayout(const akira::platform::Nv12Frame& frame) const
{
    return PlaneLayout{
        .backing = frame.backing(),
        .backingSize = frame.backingSize(),
        .width = frame.width(),
        .height = frame.height(),
        .luma = frame.luma(),
        .chroma = frame.chroma(),
        .decoderBuffer = m_decoder_sampling == DecoderSampling::Broken
            ? VK_NULL_HANDLE
            : frame.output().transform(&akira::platform::vulkan::DecoderOutput::buffer).value_or(VK_NULL_HANDLE),
    };
}

bool VulkanRenderer::decoderSamplingMatches(const PlaneLayout& layout)
{
    const std::uint32_t rows = std::min(layout.height, SamplingProbeRows);
    const VkDeviceSize offset = layout.luma.offset + VkDeviceSize{ layout.luma.pitch } * ((layout.height - rows) / 2);
    const VkDeviceSize size = VkDeviceSize{ layout.luma.pitch } * (rows - 1) + layout.width;
    if (rows == 0 || offset + size > layout.backingSize)
        return false;

    const VkBufferCreateInfo info{
        .sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,
        .size = size,
        .usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT,
        .sharingMode = VK_SHARING_MODE_EXCLUSIVE,
    };
    VkBuffer bufferHandle = VK_NULL_HANDLE;
    if (!succeeded(vkCreateBuffer(m_device, &info, nullptr, &bufferHandle), "vkCreateBuffer (sampling probe)"))
        return false;
    Buffer buffer(m_device, bufferHandle);
    VkMemoryRequirements requirements{};
    vkGetBufferMemoryRequirements(m_device, buffer.get(), &requirements);
    const auto type = m_gpu.findMemoryType(requirements.memoryTypeBits,
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    if (!type)
        return false;
    const VkMemoryAllocateInfo allocation{
        .sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,
        .allocationSize = requirements.size,
        .memoryTypeIndex = *type,
    };
    VkDeviceMemory memoryHandle = VK_NULL_HANDLE;
    if (!succeeded(vkAllocateMemory(m_device, &allocation, nullptr, &memoryHandle), "vkAllocateMemory (sampling probe)"))
        return false;
    DeviceMemory memory(m_device, memoryHandle);
    void* mapped = nullptr;
    if (!succeeded(vkBindBufferMemory(m_device, buffer.get(), memory.get(), 0), "vkBindBufferMemory (sampling probe)") ||
        !succeeded(vkMapMemory(m_device, memory.get(), 0, VK_WHOLE_SIZE, 0, &mapped), "vkMapMemory (sampling probe)"))
        return false;

    const VkCommandPoolCreateInfo poolInfo{
        .sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO,
        .flags = VK_COMMAND_POOL_CREATE_TRANSIENT_BIT,
        .queueFamilyIndex = m_gpu.queueFamilyIndex(),
    };
    VkCommandPool poolHandle = VK_NULL_HANDLE;
    if (!succeeded(vkCreateCommandPool(m_device, &poolInfo, nullptr, &poolHandle), "vkCreateCommandPool (sampling probe)"))
        return false;
    CommandPool pool(m_device, poolHandle);
    const VkCommandBufferAllocateInfo commandInfo{
        .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,
        .commandPool = pool.get(),
        .level = VK_COMMAND_BUFFER_LEVEL_PRIMARY,
        .commandBufferCount = 1,
    };
    VkCommandBuffer cmd = VK_NULL_HANDLE;
    if (!succeeded(vkAllocateCommandBuffers(m_device, &commandInfo, &cmd), "vkAllocateCommandBuffers (sampling probe)"))
        return false;
    const VkFenceCreateInfo fenceInfo{ .sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO };
    VkFence fenceHandle = VK_NULL_HANDLE;
    if (!succeeded(vkCreateFence(m_device, &fenceInfo, nullptr, &fenceHandle), "vkCreateFence (sampling probe)"))
        return false;
    Fence fence(m_device, fenceHandle);

    const VkCommandBufferBeginInfo begin{
        .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,
        .flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT,
    };
    if (!succeeded(vkBeginCommandBuffer(cmd, &begin), "vkBeginCommandBuffer (sampling probe)"))
        return false;
    const VkBufferMemoryBarrier2 decoderWrite{
        .sType = VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER_2,
        .srcStageMask = VK_PIPELINE_STAGE_2_NONE,
        .srcAccessMask = VK_ACCESS_2_NONE,
        .dstStageMask = VK_PIPELINE_STAGE_2_COPY_BIT,
        .dstAccessMask = VK_ACCESS_2_TRANSFER_READ_BIT,
        .srcQueueFamilyIndex = VK_QUEUE_FAMILY_FOREIGN_EXT,
        .dstQueueFamilyIndex = m_gpu.queueFamilyIndex(),
        .buffer = layout.decoderBuffer,
        .offset = 0,
        .size = VK_WHOLE_SIZE,
    };
    const VkDependencyInfo acquire{
        .sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO,
        .bufferMemoryBarrierCount = 1,
        .pBufferMemoryBarriers = &decoderWrite,
    };
    vkCmdPipelineBarrier2(cmd, &acquire);
    const VkBufferCopy region{ .srcOffset = offset, .dstOffset = 0, .size = size };
    vkCmdCopyBuffer(cmd, layout.decoderBuffer, buffer.get(), 1, &region);
    const VkMemoryBarrier2 hostRead{
        .sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER_2,
        .srcStageMask = VK_PIPELINE_STAGE_2_COPY_BIT,
        .srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT,
        .dstStageMask = VK_PIPELINE_STAGE_2_HOST_BIT,
        .dstAccessMask = VK_ACCESS_2_HOST_READ_BIT,
    };
    const VkDependencyInfo release{
        .sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO,
        .memoryBarrierCount = 1,
        .pMemoryBarriers = &hostRead,
    };
    vkCmdPipelineBarrier2(cmd, &release);
    if (!succeeded(vkEndCommandBuffer(cmd), "vkEndCommandBuffer (sampling probe)"))
        return false;

    const VkCommandBufferSubmitInfo commandSubmit{
        .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_SUBMIT_INFO,
        .commandBuffer = cmd,
    };
    const VkSubmitInfo2 submit{
        .sType = VK_STRUCTURE_TYPE_SUBMIT_INFO_2,
        .commandBufferInfoCount = 1,
        .pCommandBufferInfos = &commandSubmit,
    };
    if (!succeeded(m_gpu.submit(submit, fence.get()), "vkQueueSubmit2 (sampling probe)"))
        return false;
    if (!succeeded(vkWaitForFences(m_device, 1, &fenceHandle, VK_TRUE, SamplingProbeTimeoutNs), "vkWaitForFences (sampling probe)"))
    {
        m_gpu.waitIdle();
        return false;
    }

    auto* decoded = static_cast<std::uint8_t*>(const_cast<void*>(layout.backing)) + offset;
    armDCacheFlush(decoded, static_cast<std::size_t>(size));
    return std::memcmp(mapped, decoded, static_cast<std::size_t>(size)) == 0;
}

std::shared_ptr<akira::platform::viddec::OutputMemory> VulkanRenderer::decoderOutputMemory() const
{
    if (m_device == VK_NULL_HANDLE || !m_caps.texelPlanes)
        return nullptr;
    return std::make_shared<akira::platform::vulkan::DecoderOutput>(m_device, m_gpu.physicalDevice());
}

VkShaderStageFlags VulkanRenderer::pushStages(Program program)
{
    return program == Program::Video || program == Program::Easu
        ? VkShaderStageFlags{VK_SHADER_STAGE_FRAGMENT_BIT}
        : VkShaderStageFlags{VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT};
}

VulkanRenderer::FsrConfig VulkanRenderer::fsrConfig(int inputWidth, int inputHeight, VkExtent2D display) const
{
    FsrConfig config{
        .rcas = m_stream.rcasEnabled(),
        .dithering = m_stream.ditheringEnabled(),
        .sharpness = m_stream.rcasSharpness(),
        .inputWidth = inputWidth,
        .inputHeight = inputHeight,
        .display = display,
    };

    const int displayWidth = static_cast<int>(display.width);
    const int displayHeight = static_cast<int>(display.height);
    const int targetH = m_stream_state.easuTargetHeight();
    const int targetW = (targetH * 16) / 9;
    if (m_stream_state.easuEnabled() && targetH > 0 && (inputWidth < targetW || inputHeight < targetH))
    {
        config.easu = true;
        config.targetWidth = targetW;
        config.targetHeight = targetH;
    }
    else
    {
        config.targetWidth = displayWidth;
        config.targetHeight = displayHeight;
    }

    config.supersampling = config.targetWidth > displayWidth || config.targetHeight > displayHeight;
    config.rcasTarget = config.rcas && (config.targetWidth != displayWidth || config.targetHeight != displayHeight);

    const float inputW = static_cast<float>(inputWidth);
    const float inputH = static_cast<float>(inputHeight);
    const float outputW = static_cast<float>(config.targetWidth);
    const float outputH = static_cast<float>(config.targetHeight);
    const auto bits = [](float value) { return std::bit_cast<std::uint32_t>(value); };

    config.easuConstants = {
        bits(inputW / outputW), bits(inputH / outputH),
        bits(0.5f * inputW / outputW - 0.5f), bits(0.5f * inputH / outputH - 0.5f),
        bits(1.0f / inputW), bits(1.0f / inputH), bits(1.0f / inputW), bits(-1.0f / inputH),
        bits(-1.0f / inputW), bits(2.0f / inputH), bits(1.0f / inputW), bits(2.0f / inputH),
        bits(0.0f / inputW), bits(4.0f / inputH), 0, 0,
    };
    config.rcasConstants = { bits(std::exp2(-config.sharpness)), 0, 0, 0 };
    return config;
}

bool VulkanRenderer::initialize(int frame_width, int frame_height)
{
    if (m_initialized.load(std::memory_order_acquire))
        return true;

    log::info("VulkanRenderer::initialize: frame={}x{}", frame_width, frame_height);

    m_device = m_gpu.device();

    if (!queryCapabilities() || !createSharedObjects())
        return false;

    const float saved_x = m_stream.statsOverlayX();
    const float saved_y = m_stream.statsOverlayY();
    if (saved_x >= 0.0f && saved_y >= 0.0f)
    {
        m_overlay_norm_x.store(saved_x, std::memory_order_relaxed);
        m_overlay_norm_y.store(saved_y, std::memory_order_relaxed);
    }

    m_dithering_enabled.store(m_stream.ditheringEnabled(), std::memory_order_relaxed);
    m_presentation = m_gpu.present(*this, m_display, playout());
    m_initialized.store(true, std::memory_order_release);
    log::info("VulkanRenderer: initialized (dithering={})", m_dithering_enabled.load());
    return true;
}

bool VulkanRenderer::queryCapabilities()
{
    if (!m_gpu.hasDeviceExtension(VK_EXT_EXTERNAL_MEMORY_HOST_EXTENSION_NAME))
    {
        log::error("VulkanRenderer: {} is not enabled, decoded frames cannot be sampled in place",
            VK_EXT_EXTERNAL_MEMORY_HOST_EXTENSION_NAME);
        return false;
    }

    VkPhysicalDeviceProperties2 properties{
        .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2,
    };
    vkGetPhysicalDeviceProperties2(m_gpu.physicalDevice(), &properties);

    m_caps.maxTexelBufferElements = properties.properties.limits.maxTexelBufferElements;
    m_caps.texelOffsetAlignment = std::max<VkDeviceSize>(properties.properties.limits.minTexelBufferOffsetAlignment, 1);
    m_caps.texelPlanes = queryTexelPlanes();
    if (!m_caps.texelPlanes)
    {
        log::error("VulkanRenderer: R8/RG8 uniform texel buffers are unsupported, decoded frames cannot be sampled");
        return false;
    }

    log::info("VulkanRenderer: decoded planes are sampled through uniform texel buffers");
    return true;
}

bool VulkanRenderer::queryTexelPlanes() const
{
    for (VkFormat format : { VK_FORMAT_R8_UNORM, VK_FORMAT_R8G8_UNORM })
    {
        VkFormatProperties properties{};
        vkGetPhysicalDeviceFormatProperties(m_gpu.physicalDevice(), format, &properties);
        if ((properties.bufferFeatures & VK_FORMAT_FEATURE_UNIFORM_TEXEL_BUFFER_BIT) == 0)
        {
            log::info("VulkanRenderer: format {} cannot back a uniform texel buffer", static_cast<int>(format));
            return false;
        }
    }

    return true;
}

bool VulkanRenderer::createSharedObjects()
{
    const std::array<std::span<const std::uint32_t>, ShaderCount> codes{
        std::span<const std::uint32_t>(fullscreen_vert),
        std::span<const std::uint32_t>(overlay_vert),
        std::span<const std::uint32_t>(video_frag),
        std::span<const std::uint32_t>(easu_frag),
        std::span<const std::uint32_t>(rcas_frag),
        std::span<const std::uint32_t>(pass_frag),
        std::span<const std::uint32_t>(overlay_frag),
        std::span<const std::uint32_t>(border_frag),
    };
    for (auto [index, code] : std::views::enumerate(codes))
    {
        auto module = createShaderModule(code);
        if (!module)
            return false;
        m_shared.shaders[static_cast<std::size_t>(index)] = std::move(*module);
    }

    const VkSamplerCreateInfo samplerInfo{
        .sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO,
        .magFilter = VK_FILTER_LINEAR,
        .minFilter = VK_FILTER_LINEAR,
        .mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST,
        .addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,
        .addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,
        .addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,
        .maxLod = 0.0f,
        .borderColor = VK_BORDER_COLOR_FLOAT_TRANSPARENT_BLACK,
    };
    VkSampler sampler = VK_NULL_HANDLE;
    if (!succeeded(vkCreateSampler(m_device, &samplerInfo, nullptr, &sampler), "vkCreateSampler"))
        return false;
    m_shared.sampler = Sampler(m_device, sampler);

    auto texelSetLayout = createSetLayout(VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER, 2);
    auto textureSetLayout = createSetLayout(VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1);
    if (!texelSetLayout || !textureSetLayout)
        return false;
    m_shared.texelSetLayout = std::move(*texelSetLayout);
    m_shared.textureSetLayout = std::move(*textureSetLayout);

    auto texelPipelineLayout = createPipelineLayout(m_shared.texelSetLayout.get(), pushStages(Program::Video),
        sizeof(VideoPush));
    auto texturePipelineLayout = createPipelineLayout(m_shared.textureSetLayout.get(), pushStages(Program::Pass),
        sizeof(QuadPush));
    if (!texelPipelineLayout || !texturePipelineLayout)
        return false;
    m_shared.texelPipelineLayout = std::move(*texelPipelineLayout);
    m_shared.texturePipelineLayout = std::move(*texturePipelineLayout);
    return true;
}

std::optional<VulkanRenderer::ShaderModule> VulkanRenderer::createShaderModule(std::span<const std::uint32_t> code) const
{
    const VkShaderModuleCreateInfo info{
        .sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO,
        .codeSize = code.size_bytes(),
        .pCode = code.data(),
    };
    VkShaderModule module = VK_NULL_HANDLE;
    if (!succeeded(vkCreateShaderModule(m_device, &info, nullptr, &module), "vkCreateShaderModule"))
        return std::nullopt;
    return ShaderModule(m_device, module);
}

std::optional<VulkanRenderer::DescriptorSetLayout> VulkanRenderer::createSetLayout(VkDescriptorType type,
    std::uint32_t bindings) const
{
    const std::array entries{
        VkDescriptorSetLayoutBinding{ 0, type, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr },
        VkDescriptorSetLayoutBinding{ 1, type, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr },
    };
    const VkDescriptorSetLayoutCreateInfo info{
        .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO,
        .bindingCount = std::min<std::uint32_t>(bindings, entries.size()),
        .pBindings = entries.data(),
    };
    VkDescriptorSetLayout layout = VK_NULL_HANDLE;
    if (!succeeded(vkCreateDescriptorSetLayout(m_device, &info, nullptr, &layout), "vkCreateDescriptorSetLayout"))
        return std::nullopt;
    return DescriptorSetLayout(m_device, layout);
}

std::optional<VulkanRenderer::PipelineLayout> VulkanRenderer::createPipelineLayout(VkDescriptorSetLayout setLayout,
    VkShaderStageFlags stages, std::uint32_t pushSize) const
{
    const VkPushConstantRange range{ stages, 0, pushSize };
    const VkPipelineLayoutCreateInfo info{
        .sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO,
        .setLayoutCount = 1,
        .pSetLayouts = &setLayout,
        .pushConstantRangeCount = 1,
        .pPushConstantRanges = &range,
    };
    VkPipelineLayout layout = VK_NULL_HANDLE;
    if (!succeeded(vkCreatePipelineLayout(m_device, &info, nullptr, &layout), "vkCreatePipelineLayout"))
        return std::nullopt;
    return PipelineLayout(m_device, layout);
}

std::optional<VulkanRenderer::DescriptorPool> VulkanRenderer::createDescriptorPool(VkDescriptorType type,
    std::uint32_t sets, std::uint32_t descriptors) const
{
    const VkDescriptorPoolSize size{ type, descriptors };
    const VkDescriptorPoolCreateInfo info{
        .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO,
        .maxSets = sets,
        .poolSizeCount = 1,
        .pPoolSizes = &size,
    };
    VkDescriptorPool pool = VK_NULL_HANDLE;
    if (!succeeded(vkCreateDescriptorPool(m_device, &info, nullptr, &pool), "vkCreateDescriptorPool"))
        return std::nullopt;
    return DescriptorPool(m_device, pool);
}

std::optional<VkDescriptorSet> VulkanRenderer::allocateSet(VkDescriptorPool pool, VkDescriptorSetLayout layout) const
{
    const VkDescriptorSetAllocateInfo info{
        .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO,
        .descriptorPool = pool,
        .descriptorSetCount = 1,
        .pSetLayouts = &layout,
    };
    VkDescriptorSet set = VK_NULL_HANDLE;
    if (!succeeded(vkAllocateDescriptorSets(m_device, &info, &set), "vkAllocateDescriptorSets"))
        return std::nullopt;
    return set;
}

std::optional<VulkanRenderer::RenderTarget> VulkanRenderer::createRenderTarget(VkExtent2D extent, VkFormat format,
    VkImageUsageFlags usage, VkImageAspectFlags aspect, VkDescriptorPool pool) const
{
    const VkImageCreateInfo imageInfo{
        .sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO,
        .imageType = VK_IMAGE_TYPE_2D,
        .format = format,
        .extent = { extent.width, extent.height, 1 },
        .mipLevels = 1,
        .arrayLayers = 1,
        .samples = VK_SAMPLE_COUNT_1_BIT,
        .tiling = VK_IMAGE_TILING_OPTIMAL,
        .usage = usage,
        .sharingMode = VK_SHARING_MODE_EXCLUSIVE,
        .initialLayout = VK_IMAGE_LAYOUT_UNDEFINED,
    };
    VkImage imageHandle = VK_NULL_HANDLE;
    if (!succeeded(vkCreateImage(m_device, &imageInfo, nullptr, &imageHandle), "vkCreateImage (render target)"))
        return std::nullopt;
    Image image(m_device, imageHandle);

    VkMemoryRequirements requirements{};
    vkGetImageMemoryRequirements(m_device, image.get(), &requirements);
    auto type = m_gpu.findMemoryType(requirements.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    if (!type)
        type = m_gpu.findMemoryType(requirements.memoryTypeBits, 0);
    if (!type)
    {
        log::error("VulkanRenderer: no memory type for a {}x{} render target", extent.width, extent.height);
        return std::nullopt;
    }

    const VkMemoryAllocateInfo allocation{
        .sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,
        .allocationSize = requirements.size,
        .memoryTypeIndex = *type,
    };
    VkDeviceMemory memoryHandle = VK_NULL_HANDLE;
    if (!succeeded(vkAllocateMemory(m_device, &allocation, nullptr, &memoryHandle), "vkAllocateMemory (render target)"))
        return std::nullopt;
    DeviceMemory memory(m_device, memoryHandle);
    if (!succeeded(vkBindImageMemory(m_device, image.get(), memory.get(), 0), "vkBindImageMemory (render target)"))
        return std::nullopt;

    const VkImageViewCreateInfo viewInfo{
        .sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO,
        .image = image.get(),
        .viewType = VK_IMAGE_VIEW_TYPE_2D,
        .format = format,
        .subresourceRange = { aspect, 0, 1, 0, 1 },
    };
    VkImageView viewHandle = VK_NULL_HANDLE;
    if (!succeeded(vkCreateImageView(m_device, &viewInfo, nullptr, &viewHandle), "vkCreateImageView (render target)"))
        return std::nullopt;
    ImageView view(m_device, viewHandle);

    VkDescriptorSet set = VK_NULL_HANDLE;
    if (pool != VK_NULL_HANDLE)
    {
        const auto allocated = allocateSet(pool, m_shared.textureSetLayout.get());
        if (!allocated)
            return std::nullopt;
        set = *allocated;
        const VkDescriptorImageInfo descriptor{ m_shared.sampler.get(), view.get(), VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
        const VkWriteDescriptorSet write{
            .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
            .dstSet = set,
            .dstBinding = 0,
            .descriptorCount = 1,
            .descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
            .pImageInfo = &descriptor,
        };
        vkUpdateDescriptorSets(m_device, 1, &write, 0, nullptr);
    }

    return RenderTarget(std::move(memory), std::move(image), std::move(view), extent, set);
}

std::optional<VkDeviceSize> VulkanRenderer::hostSize(const PlaneLayout& layout) const
{
    if (!layout.backing || layout.width == 0 || layout.height == 0)
    {
        log::error("VulkanRenderer: decoder frame has no backing memory or an empty size");
        return std::nullopt;
    }
    const VkDeviceSize required = std::max(layout.lumaEnd(), layout.chromaEnd());
    if (required > layout.backingSize)
    {
        log::error("VulkanRenderer: decoder backing of {:#x} bytes is short of the {:#x} bytes the NV12 planes "
            "span", layout.backingSize, required);
        return std::nullopt;
    }
    return required;
}

std::optional<VulkanRenderer::TexelPlanes> VulkanRenderer::stagingTexelPlanes(const PlaneLayout& layout,
    VkDeviceSize size) const
{
    const VkBufferCreateInfo info{
        .sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,
        .size = size,
        .usage = VK_BUFFER_USAGE_UNIFORM_TEXEL_BUFFER_BIT,
        .sharingMode = VK_SHARING_MODE_EXCLUSIVE,
    };
    VkBuffer bufferHandle = VK_NULL_HANDLE;
    if (!succeeded(vkCreateBuffer(m_device, &info, nullptr, &bufferHandle), "vkCreateBuffer (host planes)"))
        return std::nullopt;
    Buffer buffer(m_device, bufferHandle);

    VkMemoryRequirements requirements{};
    vkGetBufferMemoryRequirements(m_device, buffer.get(), &requirements);
    const auto type = m_gpu.findMemoryType(requirements.memoryTypeBits,
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    if (!type)
    {
        log::error("VulkanRenderer: no host-visible coherent memory type can back the plane buffer");
        return std::nullopt;
    }
    const VkMemoryAllocateInfo allocation{
        .sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,
        .allocationSize = requirements.size,
        .memoryTypeIndex = *type,
    };
    VkDeviceMemory memoryHandle = VK_NULL_HANDLE;
    if (!succeeded(vkAllocateMemory(m_device, &allocation, nullptr, &memoryHandle), "vkAllocateMemory (plane copy)"))
        return std::nullopt;
    DeviceMemory memory(m_device, memoryHandle);
    if (!succeeded(vkBindBufferMemory(m_device, buffer.get(), memory.get(), 0), "vkBindBufferMemory (plane copy)"))
        return std::nullopt;
    void* mapped = nullptr;
    if (!succeeded(vkMapMemory(m_device, memory.get(), 0, VK_WHOLE_SIZE, 0, &mapped), "vkMapMemory (plane copy)"))
        return std::nullopt;

    auto planes = texelViews(layout, buffer.get());
    if (!planes)
        return std::nullopt;
    planes->memory = std::move(memory);
    planes->buffer = std::move(buffer);
    planes->mapped = mapped;
    planes->size = static_cast<std::size_t>(size);
    return planes;
}

std::optional<VulkanRenderer::TexelPlanes> VulkanRenderer::texelViews(const PlaneLayout& layout, VkBuffer buffer) const
{
    const VkDeviceSize lumaAlignment = m_caps.texelOffsetAlignment;
    const VkDeviceSize chromaAlignment = std::lcm(m_caps.texelOffsetAlignment, VkDeviceSize{2});
    const VkDeviceSize lumaOffset = layout.luma.offset / lumaAlignment * lumaAlignment;
    const VkDeviceSize chromaOffset = layout.chroma.offset / chromaAlignment * chromaAlignment;
    const VkDeviceSize lumaRange = layout.lumaEnd() - lumaOffset;
    const VkDeviceSize chromaRange = layout.chromaEnd() - chromaOffset;

    if (lumaRange > m_caps.maxTexelBufferElements || chromaRange / 2 > m_caps.maxTexelBufferElements)
    {
        log::error("VulkanRenderer: plane spans {}/{} texels, beyond maxTexelBufferElements {}",
            lumaRange, chromaRange / 2, m_caps.maxTexelBufferElements);
        return std::nullopt;
    }

    const auto createView = [this, buffer](VkFormat format, VkDeviceSize offset,
                                VkDeviceSize size) -> std::optional<BufferView>
    {
        const VkBufferViewCreateInfo viewInfo{
            .sType = VK_STRUCTURE_TYPE_BUFFER_VIEW_CREATE_INFO,
            .buffer = buffer,
            .format = format,
            .offset = offset,
            .range = size,
        };
        VkBufferView view = VK_NULL_HANDLE;
        if (!succeeded(vkCreateBufferView(m_device, &viewInfo, nullptr, &view), "vkCreateBufferView (host plane)"))
            return std::nullopt;
        return BufferView(m_device, view);
    };

    auto lumaView = createView(VK_FORMAT_R8_UNORM, lumaOffset, lumaRange);
    auto chromaView = createView(VK_FORMAT_R8G8_UNORM, chromaOffset, chromaRange);
    if (!lumaView || !chromaView)
        return std::nullopt;

    return TexelPlanes{
        .luma = std::move(*lumaView),
        .chroma = std::move(*chromaView),
        .bases = {
            static_cast<std::uint32_t>(layout.luma.offset - lumaOffset),
            layout.luma.pitch,
            static_cast<std::uint32_t>((layout.chroma.offset - chromaOffset) / 2),
            layout.chroma.pitch / 2,
        },
    };
}

std::unique_ptr<VulkanRenderer::PlaneImport> VulkanRenderer::importPlanes(const PlaneLayout& layout,
    VkDeviceSize size, ImportCache& cache) const
{
    if (layout.chroma.offset % 2 != 0 || layout.chroma.pitch % 2 != 0)
    {
        log::error("VulkanRenderer: chroma plane offset {:#x} / pitch {} is not RG8 addressable",
            layout.chroma.offset, layout.chroma.pitch);
        return nullptr;
    }
    auto planes = layout.decoderBuffer ? texelViews(layout, layout.decoderBuffer) : stagingTexelPlanes(layout, size);
    if (!planes)
        return nullptr;
    const auto set = allocateSet(cache.pool(), m_shared.texelSetLayout.get());
    if (!set)
        return nullptr;

    const std::array views{ planes->luma.get(), planes->chroma.get() };
    const VkWriteDescriptorSet write{
        .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
        .dstSet = *set,
        .dstBinding = 0,
        .descriptorCount = static_cast<std::uint32_t>(views.size()),
        .descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER,
        .pTexelBufferView = views.data(),
    };
    vkUpdateDescriptorSets(m_device, 1, &write, 0, nullptr);
    return std::make_unique<PlaneImport>(layout, std::move(*planes), *set);
}

std::shared_ptr<VulkanRenderer::ImportCache> VulkanRenderer::createImportCache(std::uint64_t generation) const
{
    constexpr std::uint32_t slots = akira::platform::Nv12Frame::SlotCount;
    auto pool = createDescriptorPool(VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER, slots, slots * 2);
    if (!pool)
        return nullptr;
    log::info("VulkanRenderer: importing decoder generation {} through texel buffers", generation);
    return std::make_shared<ImportCache>(generation, std::move(*pool));
}

VulkanRenderer::PlaneImport* VulkanRenderer::acquireImport(const Frame& frame)
{
    PlaneLayout layout = planeLayout(*frame);
    if (layout.decoderBuffer && m_decoder_sampling == DecoderSampling::Unchecked)
    {
        m_decoder_sampling = decoderSamplingMatches(layout) ? DecoderSampling::Verified : DecoderSampling::Broken;
        if (m_decoder_sampling == DecoderSampling::Verified)
            log::info("VulkanRenderer: the GPU reads what the decoder wrote, frames are sampled in place");
        else
        {
            log::warning("VulkanRenderer: the GPU does not read what the decoder wrote, frames are copied");
            layout = planeLayout(*frame);
        }
    }
    const std::uint32_t slot = frame->slot();
    if (slot >= akira::platform::Nv12Frame::SlotCount)
    {
        log::error("VulkanRenderer: decoder slot {} is out of range", slot);
        return nullptr;
    }

    bool stale = !m_cache || m_cache->generation() != frame->generation();
    if (!stale)
    {
        if (const PlaneImport* existing = m_cache->find(slot); existing && !(existing->layout() == layout))
        {
            log::warning("VulkanRenderer: slot {} changed its plane layout, re-importing generation {}",
                slot, frame->generation());
            stale = true;
        }
    }

    Frame previous;
    {
        std::lock_guard lock(m_frame_mutex);
        previous = std::exchange(m_last_frame, frame);
    }

    if (stale)
    {
        if (m_cache)
            retire(Retired{ .frame = std::move(previous), .cache = std::move(m_cache) });
        m_cache = createImportCache(frame->generation());
        if (!m_cache)
            return nullptr;
    }

    if (PlaneImport* existing = m_cache->find(slot))
    {
        if (const std::size_t copied = existing->copyFrom(layout.backing))
        {
            ++m_copied_frames;
            m_copied_bytes += copied;
        }
        return existing;
    }
    if (m_cache->failed(slot))
        return nullptr;

    const auto size = hostSize(layout);
    if (!size)
    {
        m_cache->markFailed(slot);
        return nullptr;
    }

    auto created = importPlanes(layout, *size, *m_cache);
    if (!created && layout.decoderBuffer)
    {
        log::warning("VulkanRenderer: slot {} of generation {} cannot be sampled in place, frames are copied",
            slot, frame->generation());
        m_decoder_sampling = DecoderSampling::Broken;
        return acquireImport(frame);
    }
    if (!created)
    {
        m_cache->markFailed(slot);
        log::error("VulkanRenderer: slot {} of generation {} cannot be sampled in place, its frames are "
            "dropped", slot, frame->generation());
        return nullptr;
    }
    PlaneImport& stored = m_cache->store(slot, std::move(created));
    ++m_imported_frames;
    if (const std::size_t copied = stored.copyFrom(layout.backing))
    {
        ++m_copied_frames;
        m_copied_bytes += copied;
    }
    return &stored;
}

VkPipelineLayout VulkanRenderer::layoutFor(const PipelineKey& key) const
{
    if (key.program == Program::Video || key.program == Program::Easu)
        return m_shared.texelPipelineLayout.get();
    return m_shared.texturePipelineLayout.get();
}

VkPipeline VulkanRenderer::pipeline(const PipelineKey& key)
{
    if (const auto found = m_shared.pipelines.find(key); found != m_shared.pipelines.end())
        return found->second.get();

    auto created = createPipeline(key);
    return m_shared.pipelines.emplace(key, created ? std::move(*created) : Pipeline{}).first->second.get();
}

std::optional<VulkanRenderer::Pipeline> VulkanRenderer::createPipeline(const PipelineKey& key) const
{
    const Shader fragment = [&]
    {
        switch (key.program)
        {
            case Program::Video: return Shader::Video;
            case Program::Easu: return Shader::Easu;
            case Program::Rcas: return Shader::Rcas;
            case Program::Pass: return Shader::Pass;
            case Program::Overlay: return Shader::Overlay;
            case Program::Border: return Shader::Border;
        }
        return Shader::Pass;
    }();
    const Shader vertex = key.program == Program::Overlay ? Shader::OverlayVertex : Shader::FullscreenVertex;
    const bool specialized = key.program == Program::Video || key.program == Program::Easu;
    const bool blended = key.program == Program::Overlay || key.program == Program::Border;

    const std::array<std::uint32_t, 2> constants{
        key.dithering ? VK_TRUE : VK_FALSE,
        std::bit_cast<std::uint32_t>(m_stream.ditheringStrength()),
    };
    const std::array entries{
        VkSpecializationMapEntry{ 0, 0, sizeof(std::uint32_t) },
        VkSpecializationMapEntry{ 1, sizeof(std::uint32_t), sizeof(std::uint32_t) },
    };
    const VkSpecializationInfo specialization{
        .mapEntryCount = static_cast<std::uint32_t>(entries.size()),
        .pMapEntries = entries.data(),
        .dataSize = sizeof(constants),
        .pData = constants.data(),
    };

    const std::array stages{
        VkPipelineShaderStageCreateInfo{
            .sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
            .stage = VK_SHADER_STAGE_VERTEX_BIT,
            .module = m_shared.shaders[static_cast<std::size_t>(vertex)].get(),
            .pName = "main",
        },
        VkPipelineShaderStageCreateInfo{
            .sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
            .stage = VK_SHADER_STAGE_FRAGMENT_BIT,
            .module = m_shared.shaders[static_cast<std::size_t>(fragment)].get(),
            .pName = "main",
            .pSpecializationInfo = specialized ? &specialization : nullptr,
        },
    };

    const VkPipelineVertexInputStateCreateInfo vertexInput{
        .sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO,
    };
    const VkPipelineInputAssemblyStateCreateInfo assembly{
        .sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO,
        .topology = key.program == Program::Overlay ? VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP
                                                    : VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST,
    };
    const VkPipelineViewportStateCreateInfo viewport{
        .sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO,
        .viewportCount = 1,
        .scissorCount = 1,
    };
    const VkPipelineRasterizationStateCreateInfo rasterization{
        .sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO,
        .polygonMode = VK_POLYGON_MODE_FILL,
        .cullMode = VK_CULL_MODE_NONE,
        .frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE,
        .lineWidth = 1.0f,
    };
    const VkPipelineMultisampleStateCreateInfo multisample{
        .sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO,
        .rasterizationSamples = VK_SAMPLE_COUNT_1_BIT,
    };
    const VkPipelineDepthStencilStateCreateInfo depthStencil{
        .sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO,
    };
    const VkPipelineColorBlendAttachmentState attachment{
        .blendEnable = blended ? VK_TRUE : VK_FALSE,
        .srcColorBlendFactor = VK_BLEND_FACTOR_ONE,
        .dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA,
        .colorBlendOp = VK_BLEND_OP_ADD,
        .srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE,
        .dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA,
        .alphaBlendOp = VK_BLEND_OP_ADD,
        .colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT |
            VK_COLOR_COMPONENT_A_BIT,
    };
    const VkPipelineColorBlendStateCreateInfo colorBlend{
        .sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO,
        .attachmentCount = 1,
        .pAttachments = &attachment,
    };
    const std::array dynamics{ VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR };
    const VkPipelineDynamicStateCreateInfo dynamic{
        .sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO,
        .dynamicStateCount = static_cast<std::uint32_t>(dynamics.size()),
        .pDynamicStates = dynamics.data(),
    };

    const bool swapchain = key.target == Target::Swapchain;
    const VkFormat colorFormat = swapchain ? m_gpu.colorFormat() : OffscreenFormat;
    const VkPipelineRenderingCreateInfo rendering{
        .sType = VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO,
        .colorAttachmentCount = 1,
        .pColorAttachmentFormats = &colorFormat,
        .depthAttachmentFormat = VK_FORMAT_UNDEFINED,
        .stencilAttachmentFormat = swapchain ? m_gpu.stencilFormat() : VK_FORMAT_UNDEFINED,
    };

    const VkGraphicsPipelineCreateInfo info{
        .sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO,
        .pNext = &rendering,
        .stageCount = static_cast<std::uint32_t>(stages.size()),
        .pStages = stages.data(),
        .pVertexInputState = &vertexInput,
        .pInputAssemblyState = &assembly,
        .pViewportState = &viewport,
        .pRasterizationState = &rasterization,
        .pMultisampleState = &multisample,
        .pDepthStencilState = &depthStencil,
        .pColorBlendState = &colorBlend,
        .pDynamicState = &dynamic,
        .layout = layoutFor(key),
    };
    VkPipeline handle = VK_NULL_HANDLE;
    if (!succeeded(vkCreateGraphicsPipelines(m_device, VK_NULL_HANDLE, 1, &info, nullptr, &handle),
            "vkCreateGraphicsPipelines"))
        return std::nullopt;
    return Pipeline(m_device, handle);
}

std::shared_ptr<VulkanRenderer::FsrState> VulkanRenderer::createFsr(const FsrConfig& config) const
{
    if (!config.easu && !config.rcas)
        return nullptr;

    log::info("VulkanRenderer::createFsr: input={}x{} target={}x{} display={}x{} ss={} ratio={:.2f}x{:.2f}",
        config.inputWidth, config.inputHeight, config.targetWidth, config.targetHeight, config.display.width,
        config.display.height, config.supersampling,
        static_cast<float>(config.targetWidth) / static_cast<float>(config.inputWidth),
        static_cast<float>(config.targetHeight) / static_cast<float>(config.inputHeight));

    auto pool = createDescriptorPool(VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 2, 2);
    if (!pool)
        return nullptr;

    const VkExtent2D target{ static_cast<std::uint32_t>(config.targetWidth),
        static_cast<std::uint32_t>(config.targetHeight) };
    constexpr VkImageUsageFlags usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
    auto easu = createRenderTarget(target, OffscreenFormat, usage, VK_IMAGE_ASPECT_COLOR_BIT, pool->get());
    if (!easu)
        return nullptr;

    std::optional<RenderTarget> rcas;
    if (config.rcasTarget)
    {
        rcas = createRenderTarget(target, OffscreenFormat, usage, VK_IMAGE_ASPECT_COLOR_BIT, pool->get());
        if (!rcas)
            return nullptr;
    }

    log::info("VulkanRenderer::createFsr: initialized, sharpness={}", config.sharpness);
    return std::make_shared<FsrState>(config, std::move(*pool), std::move(*easu), std::move(rcas));
}

auto VulkanRenderer::upscaling() const -> play::UpscalingSummary
{
    std::lock_guard lock(m_fsr_summary_mutex);
    return m_fsr_summary;
}

void VulkanRenderer::publishFsrSummary(const FsrState* fsr)
{
    FsrSummary summary;
    if (fsr)
    {
        const FsrConfig& config = fsr->config();
        summary = FsrSummary{
            .active = true,
            .easu = config.easu,
            .rcas = config.rcas,
            .supersampling = config.supersampling,
            .sharpness = config.sharpness,
            .inputHeight = config.inputHeight,
            .targetHeight = config.targetHeight,
            .displayHeight = static_cast<int>(config.display.height),
        };
    }
    std::lock_guard lock(m_fsr_summary_mutex);
    m_fsr_summary = summary;
}

void VulkanRenderer::retire(Retired retired)
{
    m_gpu.retireAfterFrame([retired = std::move(retired)] {});
}


void VulkanRenderer::setColour(const play::ColourAdjustments& colour)
{
    const std::scoped_lock lock(m_colour_mutex);
    m_colour = colour;
}

void VulkanRenderer::setDithering(bool enabled)
{
    if (m_dithering_enabled.exchange(enabled, std::memory_order_relaxed) != enabled)
        log::info("VulkanRenderer: switching dithering to {}", enabled);
}


void VulkanRenderer::setPaused(bool paused)
{
    m_paused.store(paused, std::memory_order_relaxed);
    if (m_presentation)
        m_presentation->paused(paused);
}

void VulkanRenderer::draw(Frame frame)
{
    if (!m_initialized.load(std::memory_order_acquire) || !frame)
        return;

    if (m_paused.load(std::memory_order_relaxed))
        return;

    m_frames.push(std::move(frame));
    m_frame_bound.store(true, std::memory_order_release);
}

void VulkanRenderer::presentFrame(Frame frame)
{
    draw(std::move(frame));
    const std::uint32_t streamRate = m_stream_rate.arrived(play::StreamRate::Clock::now(), playout().sourceRate);
    if (m_presentation)
        m_presentation->sourceRate(streamRate);

    if (!m_frame_bound.load(std::memory_order_acquire) || m_paused.load(std::memory_order_relaxed))
        return;

    m_presentation->frameReady();
}

auto VulkanRenderer::playout() const -> play::Playout
{
    return play::Playout{
        .sourceRate = static_cast<std::uint32_t>(play::toInt(m_stream.videoFps(m_stream_state.profile()))),
        .paced = m_stream.framePacing(),
    };
}

void VulkanRenderer::record(FrameRecorder& frame)
{
    renderVideo(frame);
}

void VulkanRenderer::recordPresentedFrame()
{
    const auto now = std::chrono::steady_clock::now();
    if (!m_render_fps_init)
    {
        m_render_fps_start = now;
        m_render_frame_count = 0;
        m_render_fps_init = true;
    }

    m_render_frame_count++;
    const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(now - m_render_fps_start).count();
    if (elapsed >= 1000)
    {
        m_render_fps.store(static_cast<float>(m_render_frame_count * 1000) / static_cast<float>(elapsed),
            std::memory_order_relaxed);
        log::info("VulkanRenderer: {} frames presented, {} copied on the CPU, {} planes imported in {} ms",
            m_render_frame_count, m_copied_frames, m_imported_frames, elapsed);
        m_render_frame_count = 0;
        m_copied_frames = 0;
        m_imported_frames = 0;
        m_render_fps_start = now;
    }
}

void VulkanRenderer::renderVideo(FrameRecorder& frameRecorder)
{
    std::lock_guard renderLock(m_render_mutex);
    if (!m_initialized.load(std::memory_order_acquire) || !m_frame_bound.load(std::memory_order_acquire))
        return;

    Frame frame;
    if (const std::optional<play::FrameQueue<Frame>::Arrival> arrived = m_frames.take())
    {
        frame = arrived->frame;
        m_screen_delay.taken(arrived->at);
        m_screen_delay.shown(play::ScreenDelay::Clock::now());
    }
    if (!frame)
    {
        const std::scoped_lock lock(m_frame_mutex);
        frame = m_last_frame;
    }
    if (!frame)
        return;
    const bool arriving = frame != m_last_frame;

    const int width = static_cast<int>(frame->width());
    const int height = static_cast<int>(frame->height());
    if (width != m_configured_width || height != m_configured_height)
    {
        log::info("VulkanRenderer: frame size {}x{} -> {}x{}", m_configured_width, m_configured_height,
            width, height);
        if (m_fsr)
            retire(Retired{ .fsr = std::move(m_fsr) });
        const int targetH = m_stream_state.easuTargetHeight();
        const int targetW = (targetH * 16) / 9;
        const bool easuNeeded = m_stream_state.easuEnabled() && targetH > 0 && (width < targetW || height < targetH);
        m_fsr_pending = easuNeeded || m_stream.rcasEnabled();
        m_configured_width = width;
        m_configured_height = height;
        publishFsrSummary(nullptr);
    }

    const VkExtent2D extent = frameRecorder.extent();
    if (m_fsr && (m_fsr->config().display.width != extent.width || m_fsr->config().display.height != extent.height))
    {
        retire(Retired{ .fsr = std::move(m_fsr) });
        m_fsr_pending = true;
    }
    if (m_fsr_pending)
    {
        m_fsr = createFsr(fsrConfig(width, height, extent));
        m_fsr_pending = false;
        publishFsrSummary(m_fsr.get());
    }

    if (arriving)
    {
        const std::int64_t timestamp = frame->timestampNs();
        if (timestamp < m_drawn_timestamp)
        {
            log::warning("VulkanRenderer: drawing frame {} (slot {}) after frame {} (slot {}), {} us back in time",
                timestamp, frame->slot(), m_drawn_timestamp, m_drawn_slot, (m_drawn_timestamp - timestamp) / 1000);
        }
        m_drawn_timestamp = timestamp;
        m_drawn_slot = frame->slot();
    }
    const std::uint64_t copiedBefore = m_copied_bytes;
    PlaneImport* import = arriving ? acquireImport(frame) : (m_cache ? m_cache->find(frame->slot()) : nullptr);
    if (m_copied_bytes != copiedBefore)
        frameRecorder.copied(static_cast<std::size_t>(m_copied_bytes - copiedBefore));
    if (!import)
        return;
    if (arriving)
        recordAcquire(frameRecorder, *import);

    Retired retired{ .frame = frame, .cache = m_cache, .fsr = m_fsr };
    const PlaneLayout& layout = import->layout();
    play::ColourAdjustments colour;
    {
        const std::scoped_lock lock(m_colour_mutex);
        colour = m_colour;
    }
    const VideoPush push{
        .planes = import->bases(),
        .size = { layout.width, layout.height, layout.chromaWidth(), layout.chromaHeight() },
        .colour = colour.shaderConstants(),
    };

    VkCommandBuffer cmd = frameRecorder.commands();
    if (m_fsr)
        drawVideoFsr(frameRecorder, *import, *m_fsr, push);
    else if (frameRecorder.beginRendering())
        drawPass(cmd,
            PipelineKey{ .program = Program::Video, .target = Target::Swapchain,
                .dithering = m_dithering_enabled.load(std::memory_order_relaxed) },
            extent, import->descriptorSet(), std::as_bytes(std::span(&push, 1)));


    retire(std::move(retired));
    recordPresentedFrame();
}

void VulkanRenderer::recordAcquire(FrameRecorder& frame, const PlaneImport& import)
{
    const VkCommandBuffer upload = frame.uploads();
    const bool fromDecoder = import.layout().decoderBuffer != VK_NULL_HANDLE;
    const VkMemoryBarrier2 memory{
        .sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER_2,
        .srcStageMask = VK_PIPELINE_STAGE_2_HOST_BIT,
        .srcAccessMask = VK_ACCESS_2_HOST_WRITE_BIT,
        .dstStageMask = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,
        .dstAccessMask = VK_ACCESS_2_SHADER_SAMPLED_READ_BIT,
    };
    const VkBufferMemoryBarrier2 decoderWrite{
        .sType = VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER_2,
        .srcStageMask = VK_PIPELINE_STAGE_2_NONE,
        .srcAccessMask = VK_ACCESS_2_NONE,
        .dstStageMask = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,
        .dstAccessMask = VK_ACCESS_2_SHADER_SAMPLED_READ_BIT,
        .srcQueueFamilyIndex = VK_QUEUE_FAMILY_FOREIGN_EXT,
        .dstQueueFamilyIndex = m_gpu.queueFamilyIndex(),
        .buffer = import.layout().decoderBuffer,
        .offset = 0,
        .size = VK_WHOLE_SIZE,
    };
    const VkDependencyInfo acquire{
        .sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO,
        .memoryBarrierCount = 1,
        .pMemoryBarriers = &memory,
        .bufferMemoryBarrierCount = fromDecoder ? 1u : 0u,
        .pBufferMemoryBarriers = fromDecoder ? &decoderWrite : nullptr,
    };
    vkCmdPipelineBarrier2(upload, &acquire);
}

void VulkanRenderer::drawPass(VkCommandBuffer cmd, const PipelineKey& key, VkExtent2D extent, VkDescriptorSet set,
    std::span<const std::byte> push)
{
    const VkPipeline handle = pipeline(key);
    if (handle == VK_NULL_HANDLE)
        return;

    const VkPipelineLayout layout = layoutFor(key);
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, handle);
    setViewport(cmd, extent);
    if (set != VK_NULL_HANDLE)
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, layout, 0, 1, &set, 0, nullptr);
    if (!push.empty())
        vkCmdPushConstants(cmd, layout, pushStages(key.program), 0, static_cast<std::uint32_t>(push.size()),
            push.data());
    vkCmdDraw(cmd, key.program == Program::Overlay ? 4 : 3, 1, 0, 0);
}

void VulkanRenderer::renderOffscreen(VkCommandBuffer cmd, const RenderTarget& target, const PipelineKey& key,
    VkDescriptorSet set, std::span<const std::byte> push)
{
    imageBarrier(cmd, target.image(), VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED,
        VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_NONE,
        VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT);

    const VkRenderingAttachmentInfo color{
        .sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO,
        .imageView = target.view(),
        .imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
        .loadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE,
        .storeOp = VK_ATTACHMENT_STORE_OP_STORE,
    };
    const VkRenderingInfo info{
        .sType = VK_STRUCTURE_TYPE_RENDERING_INFO,
        .renderArea = { { 0, 0 }, target.extent() },
        .layerCount = 1,
        .colorAttachmentCount = 1,
        .pColorAttachments = &color,
    };
    vkCmdBeginRendering(cmd, &info);
    drawPass(cmd, key, target.extent(), set, push);
    vkCmdEndRendering(cmd);

    imageBarrier(cmd, target.image(), VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
        VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
        VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,
        VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
}

void VulkanRenderer::drawVideoFsr(FrameRecorder& frame, const PlaneImport& import, const FsrState& fsr,
    VideoPush push)
{
    const VkCommandBuffer cmd = frame.commands();
    const FsrConfig& config = fsr.config();
    const VkExtent2D extent = frame.extent();
    push.easu = config.easuConstants;

    frame.endRendering();

    const RenderTarget& easu = fsr.easuTarget();
    const PipelineKey first = config.easu
        ? PipelineKey{ .program = Program::Easu, .target = Target::Offscreen, .dithering = config.dithering }
        : PipelineKey{ .program = Program::Video, .target = Target::Offscreen,
              .dithering = m_dithering_enabled.load(std::memory_order_relaxed) };
    renderOffscreen(cmd, easu, first, import.descriptorSet(), std::as_bytes(std::span(&push, 1)));

    const auto rcasPush = std::as_bytes(std::span(config.rcasConstants));
    if (const RenderTarget* rcas = fsr.rcasTarget())
    {
        renderOffscreen(cmd, *rcas, PipelineKey{ .program = Program::Rcas, .target = Target::Offscreen },
            easu.descriptorSet(), rcasPush);
        if (!frame.beginRendering())
            return;
        drawPass(cmd, PipelineKey{ .program = Program::Pass, .target = Target::Swapchain }, extent,
            rcas->descriptorSet(), {});
        return;
    }

    if (!frame.beginRendering())
        return;
    if (config.rcas)
        drawPass(cmd, PipelineKey{ .program = Program::Rcas, .target = Target::Swapchain }, extent,
            easu.descriptorSet(), rcasPush);
    else
        drawPass(cmd, PipelineKey{ .program = Program::Pass, .target = Target::Swapchain }, extent,
            easu.descriptorSet(), {});
}


void VulkanRenderer::cleanup()
{
    if (!m_initialized.exchange(false, std::memory_order_acq_rel))
        return;

    log::info("VulkanRenderer::cleanup");

    m_presentation.reset();

    std::lock_guard renderLock(m_render_mutex);
    Retired retired{ .fsr = std::move(m_fsr) };
    {
        std::lock_guard lock(m_frame_mutex);
        m_frames.clear();
        retired.frame = std::move(m_last_frame);
        retired.cache = std::move(m_cache);
    }
    m_frame_bound.store(false, std::memory_order_release);
    m_fsr_pending = false;
    m_configured_width = 0;
    m_configured_height = 0;
    publishFsrSummary(nullptr);

    retire(std::move(retired));
    m_gpu.retireAfterFrame([shared = std::make_shared<SharedObjects>(std::move(m_shared))] {});
    m_shared = SharedObjects{};
}

void VulkanRenderer::waitIdle()
{
    if (m_device == VK_NULL_HANDLE)
        return;

    succeeded(m_gpu.waitIdle(), "vkQueueWaitIdle");
}


bool VulkanRenderer::captureLastFrame(std::vector<uint8_t>& rgba, int& width, int& height)
{
    if (!m_initialized.load(std::memory_order_acquire))
        return false;

    Frame held;
    {
        std::lock_guard lock(m_frame_mutex);
        held = m_last_frame;
    }
    if (!held || held->width() == 0 || held->height() == 0 || !held->backing())
        return false;

    const PlaneLayout layout = planeLayout(*held);
    const int srcW = static_cast<int>(layout.width);
    const int srcH = static_cast<int>(layout.height);

    int dstW = CAPTURE_WIDTH;
    int dstH = (int)((int64_t)dstW * srcH / srcW) & ~1;
    if (dstH <= 0)
        dstH = CAPTURE_WIDTH * 9 / 16;

    using Scaler = std::unique_ptr<SwsContext, decltype(&sws_freeContext)>;
    Scaler sws(sws_getContext(srcW, srcH, AV_PIX_FMT_NV12, dstW, dstH, AV_PIX_FMT_RGBA, SWS_BILINEAR, nullptr,
                   nullptr, nullptr),
        &sws_freeContext);
    if (!sws)
        return false;
    sws_setColorspaceDetails(sws.get(), sws_getCoefficients(SWS_CS_ITU709), 0, sws_getCoefficients(SWS_CS_DEFAULT),
        1, 0, 1 << 16, 1 << 16);

    const auto* base = static_cast<const uint8_t*>(layout.backing);
    const std::array<const uint8_t*, 4> src{ base + layout.luma.offset, base + layout.chroma.offset, nullptr, nullptr };
    const std::array<int, 4> srcStride{ static_cast<int>(layout.luma.pitch), static_cast<int>(layout.chroma.pitch),
        0, 0 };

    rgba.assign((size_t)dstW * dstH * 4, 0);
    const std::array<uint8_t*, 4> dst{ rgba.data(), nullptr, nullptr, nullptr };
    const std::array<int, 4> dstStride{ dstW * 4, 0, 0, 0 };

    const int scaled = sws_scale(sws.get(), src.data(), srcStride.data(), 0, srcH, dst.data(), dstStride.data());
    if (scaled <= 0)
    {
        rgba.clear();
        return false;
    }

    width = dstW;
    height = dstH;
    return true;
}

}

