#pragma once

#include <vulkan/vulkan.hpp>

#include <vector>
#include <string>

#include "LDVimage.hpp"

namespace lets {
    struct HDRIData {
        std::vector<std::uint16_t> pixels; // RGBA, 16-bit half float per channel
        std::uint32_t width{0};
        std::uint32_t height{0};

        [[nodiscard]] std::size_t size_bytes() const { return pixels.size() * sizeof(std::uint16_t); }
    };

    HDRIData load_High_dynamic_range_image(const std::string &path);

    /**
     * Converts an equirectangular HDRI into a cubemap with a compute shader.
     * Blocks until the GPU is done. The caller owns the returned image.
     */
    [[nodiscard]] Image create_cubemap_from_hdri(Context *ctx, const HDRIData &hdri, std::uint32_t face_size, vk::ShaderModule shader, std::uint32_t mip_count);
}
