#pragma once

#include <cstdint>

#include <vulkan/vulkan.hpp>

#include "LDVimage.hpp"

namespace lets {
    class Context;

    // compiled compute shaders
    struct IBLShaders {
        vk::ShaderModule irradiance;
        vk::ShaderModule prefilter;
        vk::ShaderModule brdf_lut;
    };

    class IBLEnvironment {
    public:
        void create(Context *ctx, const Image &environment, std::uint32_t environment_size, const IBLShaders &shaders);

        void destroy();

        [[nodiscard]] vk::DescriptorSetLayout layout() const { return layout_; }
        [[nodiscard]] vk::DescriptorSet set() const { return set_; }

        [[nodiscard]] static float prefilter_max_lod();

    private:
        Context *context_{nullptr};
        Image irradiance_;
        Image prefiltered_;
        Image brdf_lut_;
        vk::Sampler sampler_{};
        vk::DescriptorSetLayout layout_{};
        vk::DescriptorPool pool_{};
        vk::DescriptorSet set_{};
    };
}
