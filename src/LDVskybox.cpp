#include "LDVskybox.hpp"

#include "LDVcontext.hpp"
#include "LDVdescriptor.hpp"
#include "LDVpipeline.hpp"


namespace lets {
    void Skybox::create(Context *ctx, const std::string &path) {
        context_ = ctx;

        Shader cubemap_compute{};
        cubemap_compute.create(ctx, "shaders/cube_compute.spv");

        cubemap_data_ = load_High_dynamic_range_image(path);
        // std::println("HDR Image {}, {}, {}", sky_hdri_data.width, sky_hdri_data.height, sky_hdri_data.pixels.size());

        // for face size
        // 2048×1024	512
        // 4096×2048	1024
        // panorama_width / 4
        cubemap_image_ = create_cubemap_from_hdri(ctx, cubemap_data_, 512, cubemap_compute.get_module());
        cubemap_image_index_ = ctx->get_descriptor_manager().add_texture(cubemap_image_.view());

        cubemap_compute.destroy();
    }

    void Skybox::destroy() {
        context_->get_descriptor_manager().remove_texture(cubemap_image_index_);
        cubemap_image_.destroy();
    }
}
