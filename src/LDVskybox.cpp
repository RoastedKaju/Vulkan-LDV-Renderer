#include "LDVskybox.hpp"

#include "LDVcommon.hpp"
#include "LDVcontext.hpp"
#include "LDVdescriptor.hpp"
#include "LDVpipeline.hpp"


namespace lets {
    void Skybox::create(Context *ctx, const std::string &path) {
        context_ = ctx;

        cubemap_data_ = load_High_dynamic_range_image(path);

        // face size: panorama_width / 4 (2048x1024 -> 512, 4096x2048 -> 1024)
        constexpr std::uint32_t face_size = 512;

        Shader cubemap_compute{};
        cubemap_compute.create(ctx, "shaders/cube_compute.spv");
        cubemap_image_ = create_cubemap_from_hdri(ctx, cubemap_data_, face_size, cubemap_compute.get_module(), mip_levels(face_size, face_size));
        cubemap_image_index_ = ctx->get_descriptor_manager().add_texture(cubemap_image_.view());
        cubemap_compute.destroy();

        // image based lighting maps
        Shader irradiance_compute{};
        irradiance_compute.create(ctx, "shaders/ibl_irradiance.spv");
        Shader prefilter_compute{};
        prefilter_compute.create(ctx, "shaders/ibl_prefilter.spv");
        Shader brdf_compute{};
        brdf_compute.create(ctx, "shaders/ibl_brdf.spv");

        const IBLShaders shaders{
            .irradiance = irradiance_compute.get_module(),
            .prefilter = prefilter_compute.get_module(),
            .brdf_lut = brdf_compute.get_module(),

        };

        ibl_.create(ctx, cubemap_image_, face_size, shaders);

        brdf_compute.destroy();
        prefilter_compute.destroy();
        irradiance_compute.destroy();
    }

    void Skybox::destroy() {
        ibl_.destroy();
        context_->get_descriptor_manager().remove_texture(cubemap_image_index_);
        cubemap_image_.destroy();
    }
}
