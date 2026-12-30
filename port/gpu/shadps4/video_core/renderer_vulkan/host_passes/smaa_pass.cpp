// SPDX-License-Identifier: GPL-2.0-or-later

#include <array>
#include <cstdio>
#include <cstring>

#include "video_core/host_shaders/AreaTex.h"
#include "video_core/host_shaders/SearchTex.h"
#include "video_core/host_shaders/smaa_blend_comp.h"
#include "video_core/host_shaders/smaa_edges_comp.h"
#include "video_core/host_shaders/smaa_weights_comp.h"
#include "video_core/renderer_vulkan/host_passes/smaa_pass.h"

namespace Vulkan::HostPasses {
namespace {

constexpr vk::ImageSubresourceRange ColorRange{
    .aspectMask = vk::ImageAspectFlagBits::eColor, .levelCount = 1, .layerCount = 1};

void Transition(vk::CommandBuffer cmdbuf, VkImage image, vk::ImageLayout from, vk::ImageLayout to,
                vk::PipelineStageFlags2 src_stage, vk::AccessFlags2 src_access,
                vk::PipelineStageFlags2 dst_stage, vk::AccessFlags2 dst_access) {
    const vk::ImageMemoryBarrier2 barrier{
        .srcStageMask = src_stage,
        .srcAccessMask = src_access,
        .dstStageMask = dst_stage,
        .dstAccessMask = dst_access,
        .oldLayout = from,
        .newLayout = to,
        .image = vk::Image{image},
        .subresourceRange = ColorRange,
    };
    cmdbuf.pipelineBarrier2({.imageMemoryBarrierCount = 1, .pImageMemoryBarriers = &barrier});
}

} // namespace

SmaaPass::~SmaaPass() {
    if (!allocator) {
        return;
    }
    for (Frame& frame : frames) {
        DestroyTexture(frame.edges);
        DestroyTexture(frame.weights);
        DestroyTexture(frame.output);
    }
    DestroyTexture(area);
    DestroyTexture(search);
    if (staging) {
        vmaDestroyBuffer(allocator, staging, staging_allocation);
    }
}

void SmaaPass::DestroyTexture(Texture& texture) {
    texture.view.reset();
    if (texture.image) {
        vmaDestroyImage(allocator, texture.image, texture.allocation);
        texture.image = VK_NULL_HANDLE;
    }
}

bool SmaaPass::CreateTexture(Texture& texture, vk::Format format, vk::Extent2D size,
                             vk::ImageUsageFlags usage) {
    DestroyTexture(texture);
    const vk::ImageCreateInfo info{
        .imageType = vk::ImageType::e2D,
        .format = format,
        .extent = {size.width, size.height, 1},
        .mipLevels = 1,
        .arrayLayers = 1,
        .samples = vk::SampleCountFlagBits::e1,
        .usage = usage,
        .initialLayout = vk::ImageLayout::eUndefined,
    };
    const VkImageCreateInfo raw = static_cast<VkImageCreateInfo>(info);
    VmaAllocationCreateInfo allocation{};
    allocation.usage = VMA_MEMORY_USAGE_AUTO;
    if (vmaCreateImage(allocator, &raw, &allocation, &texture.image, &texture.allocation, nullptr) !=
        VK_SUCCESS) {
        texture.image = VK_NULL_HANDLE;
        return false;
    }
    auto [result, view] = device.createImageViewUnique(vk::ImageViewCreateInfo{
        .image = vk::Image{texture.image},
        .viewType = vk::ImageViewType::e2D,
        .format = format,
        .subresourceRange = ColorRange,
    });
    if (result != vk::Result::eSuccess) {
        return false;
    }
    texture.view = std::move(view);
    return true;
}

void SmaaPass::Create(vk::Device device_, VmaAllocator allocator_, u32 num_images) {
    device = device_;
    allocator = allocator_;
    frames.resize(num_images ? num_images : 1);

    auto [sampler_result, new_sampler] = device.createSamplerUnique(vk::SamplerCreateInfo{
        .magFilter = vk::Filter::eLinear,
        .minFilter = vk::Filter::eLinear,
        .mipmapMode = vk::SamplerMipmapMode::eNearest,
        .addressModeU = vk::SamplerAddressMode::eClampToEdge,
        .addressModeV = vk::SamplerAddressMode::eClampToEdge,
        .addressModeW = vk::SamplerAddressMode::eClampToEdge,
    });
    if (sampler_result != vk::Result::eSuccess) {
        return;
    }
    sampler = std::move(new_sampler);

    std::array<vk::DescriptorSetLayoutBinding, 4> bindings{};
    for (u32 i = 0; i < 4; ++i) {
        bindings[i] = vk::DescriptorSetLayoutBinding{
            .binding = i,
            .descriptorType = i < 3 ? vk::DescriptorType::eCombinedImageSampler
                                    : vk::DescriptorType::eStorageImage,
            .descriptorCount = 1,
            .stageFlags = vk::ShaderStageFlagBits::eCompute,
        };
    }
    auto [layout_result, layout] = device.createDescriptorSetLayoutUnique({
        .flags = vk::DescriptorSetLayoutCreateFlagBits::ePushDescriptorKHR,
        .bindingCount = u32(bindings.size()),
        .pBindings = bindings.data(),
    });
    if (layout_result != vk::Result::eSuccess) {
        return;
    }
    set_layout = std::move(layout);

    const vk::PushConstantRange constants{
        .stageFlags = vk::ShaderStageFlagBits::eCompute, .offset = 0, .size = 4 * sizeof(float)};
    auto [pipeline_layout_result, new_layout] = device.createPipelineLayoutUnique({
        .setLayoutCount = 1,
        .pSetLayouts = &set_layout.get(),
        .pushConstantRangeCount = 1,
        .pPushConstantRanges = &constants,
    });
    if (pipeline_layout_result != vk::Result::eSuccess) {
        return;
    }
    pipeline_layout = std::move(new_layout);

    const auto build = [&](const auto& code, vk::UniquePipeline& pipeline) {
        auto [module_result, module] = device.createShaderModuleUnique(
            {.codeSize = sizeof(code), .pCode = reinterpret_cast<const u32*>(&code[0])});
        if (module_result != vk::Result::eSuccess) {
            return false;
        }
        const vk::ComputePipelineCreateInfo info{
            .stage = {.stage = vk::ShaderStageFlagBits::eCompute, .module = *module, .pName = "main"},
            .layout = *pipeline_layout,
        };
        auto [pipeline_result, built] = device.createComputePipelineUnique({}, info);
        if (pipeline_result != vk::Result::eSuccess) {
            return false;
        }
        pipeline = std::move(built);
        return true;
    };
    ready = build(SMAA_EDGES_COMP, pipelines[0]) && build(SMAA_WEIGHTS_COMP, pipelines[1]) &&
            build(SMAA_BLEND_COMP, pipelines[2]);
    if (!ready) {
        std::printf("SMAA: could not create the pipelines; anti-aliasing is off\n");
    }
}

bool SmaaPass::UploadTables(vk::CommandBuffer cmdbuf) {
    const auto usage = vk::ImageUsageFlagBits::eSampled | vk::ImageUsageFlagBits::eTransferDst;
    if (!CreateTexture(area, vk::Format::eR8G8Unorm, {AREATEX_WIDTH, AREATEX_HEIGHT}, usage) ||
        !CreateTexture(search, vk::Format::eR8Unorm, {SEARCHTEX_WIDTH, SEARCHTEX_HEIGHT}, usage)) {
        return false;
    }
    VkBufferCreateInfo buffer_info{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    buffer_info.size = AREATEX_SIZE + SEARCHTEX_SIZE;
    buffer_info.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
    VmaAllocationCreateInfo allocation_info{};
    allocation_info.usage = VMA_MEMORY_USAGE_AUTO;
    allocation_info.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT |
                            VMA_ALLOCATION_CREATE_MAPPED_BIT;
    VmaAllocationInfo mapped{};
    if (vmaCreateBuffer(allocator, &buffer_info, &allocation_info, &staging, &staging_allocation,
                        &mapped) != VK_SUCCESS) {
        staging = VK_NULL_HANDLE;
        return false;
    }
    std::memcpy(mapped.pMappedData, areaTexBytes, AREATEX_SIZE);
    std::memcpy(static_cast<u8*>(mapped.pMappedData) + AREATEX_SIZE, searchTexBytes, SEARCHTEX_SIZE);
    vmaFlushAllocation(allocator, staging_allocation, 0, VK_WHOLE_SIZE);

    const auto copy = [&](Texture& texture, u32 offset, u32 width, u32 height) {
        Transition(cmdbuf, texture.image, vk::ImageLayout::eUndefined,
                   vk::ImageLayout::eTransferDstOptimal, vk::PipelineStageFlagBits2::eTopOfPipe, {},
                   vk::PipelineStageFlagBits2::eTransfer, vk::AccessFlagBits2::eTransferWrite);
        const vk::BufferImageCopy region{
            .bufferOffset = offset,
            .imageSubresource = {.aspectMask = vk::ImageAspectFlagBits::eColor, .layerCount = 1},
            .imageExtent = {width, height, 1},
        };
        cmdbuf.copyBufferToImage(vk::Buffer{staging}, vk::Image{texture.image},
                                 vk::ImageLayout::eTransferDstOptimal, region);
        Transition(cmdbuf, texture.image, vk::ImageLayout::eTransferDstOptimal,
                   vk::ImageLayout::eShaderReadOnlyOptimal, vk::PipelineStageFlagBits2::eTransfer,
                   vk::AccessFlagBits2::eTransferWrite, vk::PipelineStageFlagBits2::eComputeShader,
                   vk::AccessFlagBits2::eShaderRead);
    };
    copy(area, 0, AREATEX_WIDTH, AREATEX_HEIGHT);
    copy(search, AREATEX_SIZE, SEARCHTEX_WIDTH, SEARCHTEX_HEIGHT);
    return true;
}

vk::ImageView SmaaPass::Render(vk::CommandBuffer cmdbuf, vk::ImageView input, vk::Extent2D size) {
    if (!ready || size.width == 0 || size.height == 0) {
        return input;
    }
    if (!tables_uploaded) {
        if (!UploadTables(cmdbuf)) {
            ready = false;
            return input;
        }
        tables_uploaded = true;
    }

    Frame& frame = frames[next_frame];
    next_frame = (next_frame + 1) % u32(frames.size());
    if (frame.size.width != size.width || frame.size.height != size.height) {
        const auto usage = vk::ImageUsageFlagBits::eSampled | vk::ImageUsageFlagBits::eStorage;
        if (!CreateTexture(frame.edges, vk::Format::eR8G8Unorm, size, usage) ||
            !CreateTexture(frame.weights, vk::Format::eR8G8B8A8Unorm, size, usage) ||
            !CreateTexture(frame.output, vk::Format::eR16G16B16A16Sfloat, size,
                           usage | vk::ImageUsageFlagBits::eTransferSrc |
                               vk::ImageUsageFlagBits::eColorAttachment)) {
            frame.size = vk::Extent2D{};
            return input;
        }
        frame.size = size;
    }

    const float metrics[4] = {1.0f / float(size.width), 1.0f / float(size.height), float(size.width),
                              float(size.height)};
    const u32 groups_x = (size.width + 7) / 8;
    const u32 groups_y = (size.height + 7) / 8;
    constexpr auto compute = vk::PipelineStageFlagBits2::eComputeShader;

    const auto run = [&](u32 pass, vk::ImageView first, vk::ImageView second, vk::ImageView third,
                         Texture& target) {
        Transition(cmdbuf, target.image, vk::ImageLayout::eUndefined, vk::ImageLayout::eGeneral,
                   vk::PipelineStageFlagBits2::eAllCommands, {}, compute,
                   vk::AccessFlagBits2::eShaderStorageWrite);
        const std::array<vk::DescriptorImageInfo, 4> images{{
            {*sampler, first, vk::ImageLayout::eShaderReadOnlyOptimal},
            {*sampler, second, vk::ImageLayout::eShaderReadOnlyOptimal},
            {*sampler, third, vk::ImageLayout::eShaderReadOnlyOptimal},
            {vk::Sampler{}, *target.view, vk::ImageLayout::eGeneral},
        }};
        std::array<vk::WriteDescriptorSet, 4> writes{};
        for (u32 i = 0; i < 4; ++i) {
            writes[i] = vk::WriteDescriptorSet{
                .dstBinding = i,
                .descriptorCount = 1,
                .descriptorType = i < 3 ? vk::DescriptorType::eCombinedImageSampler
                                        : vk::DescriptorType::eStorageImage,
                .pImageInfo = &images[i],
            };
        }
        cmdbuf.bindPipeline(vk::PipelineBindPoint::eCompute, *pipelines[pass]);
        cmdbuf.pushDescriptorSetKHR(vk::PipelineBindPoint::eCompute, *pipeline_layout, 0, writes);
        cmdbuf.pushConstants(*pipeline_layout, vk::ShaderStageFlagBits::eCompute, 0, sizeof(metrics),
                             metrics);
        cmdbuf.dispatch(groups_x, groups_y, 1);
        Transition(cmdbuf, target.image, vk::ImageLayout::eGeneral,
                   vk::ImageLayout::eShaderReadOnlyOptimal, compute,
                   vk::AccessFlagBits2::eShaderStorageWrite, vk::PipelineStageFlagBits2::eAllCommands,
                   vk::AccessFlagBits2::eShaderRead);
    };

    run(0, input, input, input, frame.edges);
    run(1, *frame.edges.view, *area.view, *search.view, frame.weights);
    run(2, input, *frame.weights.view, *frame.weights.view, frame.output);
    return *frame.output.view;
}

} // namespace Vulkan::HostPasses
