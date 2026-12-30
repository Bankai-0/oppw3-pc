// SPDX-License-Identifier: GPL-2.0-or-later
// SMAA 1x on the game's finished frame, before scaling and sharpening.

#pragma once

#include <vector>

#include "common/types.h"
#include "video_core/renderer_vulkan/vk_common.h"
#include <vk_mem_alloc.h>

namespace Vulkan::HostPasses {

class SmaaPass {
public:
    SmaaPass() = default;
    ~SmaaPass();
    SmaaPass(const SmaaPass&) = delete;
    SmaaPass& operator=(const SmaaPass&) = delete;

    void Create(vk::Device device, VmaAllocator allocator, u32 num_images);

    /// Returns a smoothed copy of `input` (same size, RGBA16F, ShaderReadOnlyOptimal), or `input`
    /// itself if something could not be created.
    vk::ImageView Render(vk::CommandBuffer cmdbuf, vk::ImageView input, vk::Extent2D size);

private:
    struct Texture {
        VkImage image{};
        VmaAllocation allocation{};
        vk::UniqueImageView view{};
    };
    struct Frame {
        vk::Extent2D size{};
        Texture edges, weights, output;
    };

    bool CreateTexture(Texture& texture, vk::Format format, vk::Extent2D size, vk::ImageUsageFlags usage);
    void DestroyTexture(Texture& texture);
    bool UploadTables(vk::CommandBuffer cmdbuf);

    vk::Device device{};
    VmaAllocator allocator{};
    bool ready{false};
    bool tables_uploaded{false};

    vk::UniqueSampler sampler{};
    vk::UniqueDescriptorSetLayout set_layout{};
    vk::UniquePipelineLayout pipeline_layout{};
    vk::UniquePipeline pipelines[3]{};

    Texture area{}, search{};
    VkBuffer staging{};
    VmaAllocation staging_allocation{};

    std::vector<Frame> frames;
    u32 next_frame{};
};

} // namespace Vulkan::HostPasses
