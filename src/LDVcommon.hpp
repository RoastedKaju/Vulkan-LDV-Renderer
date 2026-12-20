#pragma once

#include <vulkan/vulkan.hpp>

namespace lets {
    inline constexpr bool validation_enabled = true;
    inline constexpr std::uint32_t frames_in_flight = 2;

    /**
     * An image barrier serves two purposes.
     * Memory synchronization: Ensures previous GPU operations finish before subsequent GPU operations access the image.
     * Image layout transition: Changes the image's layout so it can be used for a different purpose.
     */
    inline void image_barrier(const vk::CommandBuffer cmd,
                              const vk::Image image,
                              const vk::ImageAspectFlags aspect,
                              const std::uint32_t base_mip,
                              const std::uint32_t level_count,
                              const vk::ImageLayout old_layout,
                              const vk::ImageLayout new_layout,
                              const vk::PipelineStageFlags2 src_stage,
                              const vk::AccessFlags2 src_access,
                              const vk::PipelineStageFlags2 dst_stage,
                              const vk::AccessFlags2 dst_access) {
        const vk::ImageMemoryBarrier2 barrier{
            .srcStageMask = src_stage,
            .srcAccessMask = src_access,
            .dstStageMask = dst_stage,
            .dstAccessMask = dst_access,
            .oldLayout = old_layout,
            .newLayout = new_layout,
            .image = image,
            .subresourceRange = {
                .aspectMask = aspect,
                .baseMipLevel = base_mip,
                .levelCount = level_count,
                .baseArrayLayer = 0,
                .layerCount = 1,
            },
        };

        const vk::DependencyInfo dependency{
            .imageMemoryBarrierCount = 1,
            .pImageMemoryBarriers = &barrier,
        };

        cmd.pipelineBarrier2(dependency);
    }

    inline void barrier_image_range(const vk::CommandBuffer cmd,
                                    const vk::Image image,
                                    const std::uint32_t base_mip,
                                    const std::uint32_t mip_count,
                                    const std::uint32_t layer_count,
                                    const vk::ImageLayout old_layout,
                                    const vk::ImageLayout new_layout,
                                    const vk::PipelineStageFlags2 src_stage,
                                    const vk::AccessFlags2 src_access,
                                    const vk::PipelineStageFlags2 dst_stage,
                                    const vk::AccessFlags2 dst_access) {
        const vk::ImageMemoryBarrier2 barrier{
            .srcStageMask = src_stage,
            .srcAccessMask = src_access,
            .dstStageMask = dst_stage,
            .dstAccessMask = dst_access,
            .oldLayout = old_layout,
            .newLayout = new_layout,
            .srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
            .dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
            .image = image,
            .subresourceRange = {
                .aspectMask = vk::ImageAspectFlagBits::eColor,
                .baseMipLevel = base_mip,
                .levelCount = mip_count,
                .baseArrayLayer = 0,
                .layerCount = layer_count,
            },
        };
        const vk::DependencyInfo dependency{
            .imageMemoryBarrierCount = 1,
            .pImageMemoryBarriers = &barrier,
        };
        cmd.pipelineBarrier2(dependency);
    }
}
