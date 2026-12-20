#pragma once

#include <string>

#include "LDVimage.hpp"
#include "LDVcubemap.hpp"
#include "LDVibl.hpp"

namespace lets {
    class Context;

    class Skybox {
    public:
        void create(Context *ctx, const std::string &path);

        void destroy();

        [[nodiscard]] HDRIData get_hdri_data() const { return cubemap_data_; }
        [[nodiscard]] Image &get_image() { return cubemap_image_; }
        [[nodiscard]] std::uint32_t get_texture_index() const { return cubemap_image_index_; }
        [[nodiscard]] const IBLEnvironment &get_ibl() const { return ibl_; }

    private:
        Context *context_{nullptr};
        HDRIData cubemap_data_{};
        Image cubemap_image_{};
        std::uint32_t cubemap_image_index_{0}; // index into texture array
        IBLEnvironment ibl_{};
    };
}
