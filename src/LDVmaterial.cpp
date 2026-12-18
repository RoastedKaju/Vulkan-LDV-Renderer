#include "LDVmaterial.hpp"

#include "LDVcommon.hpp"
#include "LDVcontext.hpp"

namespace lets {
    void MaterialLibrary::create(Context *ctx, const Scene &scene) {
        context_ = ctx;
        default_images_.create(ctx);

        // a mesh with no material
        default_material_.base_color_texture = default_images_.base_color();
        default_material_.metallic_roughness_texture = default_images_.metallic_roughness();
        default_material_.normal_texture = default_images_.normal();
        default_material_.occlusion_texture = default_images_.occlusion();
        default_material_.emissive_texture = default_images_.emissive();

        materials_.reserve(scene.materials.size());
        for (const Material &src: scene.materials) {
            GPUMaterial material{};
            material.base_color_factor = src.base_color_factor;
            material.emissive_factor = glm::vec4(src.emissive_factor, 0.0f);
            material.metallic_factor = src.metallic_factor;
            material.roughness_factor = src.roughness_factor;
            material.normal_scale = src.normal_scale;
            material.occlusion_strength = src.occlusion_strength;
            material.alpha_cutoff = src.alpha_cutoff;
            material.alpha_mode = static_cast<std::uint32_t>(src.alpha_mode);

            // sRGB for color data, linear (UNORM) for data textures
            material.base_color_texture = texture_index(scene, src.base_color_image, true, default_images_.base_color());
            material.metallic_roughness_texture = texture_index(scene, src.metallic_roughness_image, false, default_images_.metallic_roughness());
            material.normal_texture = texture_index(scene, src.normal_image, false, default_images_.normal());
            material.occlusion_texture = texture_index(scene, src.occlusion_image, false, default_images_.occlusion());
            material.emissive_texture = texture_index(scene, src.emissive_image, true, default_images_.emissive());

            materials_.push_back(material);
        }
    }

    void MaterialLibrary::destroy() {
        if (!context_) {
            return;
        }

        auto &table = context_->get_descriptor_manager();
        for (Texture &texture: textures_) {
            table.remove_texture(texture.index);
            texture.image.destroy();
        }

        // destroy fall-back images
        default_images_.destroy();

        textures_.clear();
        cache_.clear();
        materials_.clear();
        context_ = nullptr;
    }

    const GPUMaterial &MaterialLibrary::get(const int material_index) const {
        if (material_index < 0 || static_cast<std::size_t>(material_index) >= materials_.size()) {
            return default_material_;
        }
        return materials_[static_cast<std::size_t>(material_index)];
    }

    std::uint32_t MaterialLibrary::texture_index(const Scene &scene, int image_index, bool srgb, const std::uint32_t fallback) {
        if (image_index < 0 || static_cast<std::size_t>(image_index) >= scene.images.size()) {
            return fallback;
        }

        const ImageData &data = scene.images[static_cast<std::size_t>(image_index)];
        if (data.width == 0 || data.height == 0 || data.pixels.empty()) {
            return fallback;
        }

        // already uploaded in this format by another material or mesh
        const auto key = std::make_pair(image_index, srgb);
        if (const auto found = cache_.find(key); found != cache_.end()) {
            return found->second;
        }

        Texture texture;
        const ImageDesc desc{
            .extent = {.width = data.width, .height = data.height},
            .format = srgb ? vk::Format::eR8G8B8A8Srgb : vk::Format::eR8G8B8A8Unorm,
            .usage = vk::ImageUsageFlagBits::eSampled | vk::ImageUsageFlagBits::eTransferDst,
            .mip_levels = mip_levels(data.width, data.height),
        };
        texture.image.create(context_, desc);
        texture.image.set_data(data.pixels.data(), data.pixels.size());
        texture.index = context_->get_descriptor_manager().add_texture(texture.image.view());

        const std::uint32_t index = texture.index;
        textures_.push_back(std::move(texture));
        cache_.emplace(key, index);
        return index;
    }
}
