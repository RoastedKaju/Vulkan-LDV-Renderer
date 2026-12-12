#pragma once

#include <vulkan/vulkan.hpp>

#include <vector>

namespace lets {
    class Context;

    /**
     * set 0
     * binding 0: sampled images, indexed from shaders
     * binding 1: samplers, indexed from shaders
     */
    class Descriptor {
    public:
        static constexpr std::uint32_t max_textures = 4096;
        static constexpr std::uint32_t max_samplers = 64;

        void create(Context *ctx);

        void destroy();

        [[nodiscard]] std::uint32_t add_texture(vk::ImageView view);

        [[nodiscard]] std::uint32_t reserve_texture();

        void update_texture(std::uint32_t index, vk::ImageView view) const;

        // Frees the slot for reuse. Only call this when the GPU is not using the index.
        void remove_texture(std::uint32_t index);

        [[nodiscard]] std::uint32_t add_sampler(vk::Sampler sampler);

        void remove_sampler(std::uint32_t index);

        void bind(vk::CommandBuffer cmd, vk::PipelineLayout layout, vk::PipelineBindPoint bind_point = vk::PipelineBindPoint::eGraphics) const;

        [[nodiscard]] vk::DescriptorSetLayout layout() const { return bindless_layout_; }

    private:
        Context *context_{nullptr};
        vk::DescriptorPool bindless_pool_{nullptr};
        vk::DescriptorSetLayout bindless_layout_{nullptr};
        vk::DescriptorSet bindless_set_{nullptr};

        std::vector<std::uint32_t> free_textures_;
        std::uint32_t next_texture_{0};

        std::vector<std::uint32_t> free_samplers_;
        std::uint32_t next_sampler_{0};
    };
}
