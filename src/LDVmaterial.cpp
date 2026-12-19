#include "LDVmaterial.hpp"

#include "LDVcommon.hpp"
#include "LDVcontext.hpp"

namespace lets {
    void DefaultImages::create(Context *ctx) {
        context_ = ctx;

        make(white_srgb_, vk::Format::eR8G8B8A8Srgb, {255, 255, 255, 255});
        make(black_srgb_, vk::Format::eR8G8B8A8Srgb, {0, 0, 0, 255});
        make(white_linear_, vk::Format::eR8G8B8A8Unorm, {255, 255, 255, 255});
        make(flat_normal_, vk::Format::eR8G8B8A8Unorm, {128, 128, 255, 255});
    }

    void DefaultImages::destroy() {
        if (!context_) {
            return;
        }

        release(white_srgb_);
        release(black_srgb_);
        release(white_linear_);
        release(flat_normal_);
        context_ = nullptr;
    }

    void DefaultImages::make(Entry &entry, const vk::Format format, const std::array<std::uint8_t, 4> &rgba) const {
        const ImageDesc desc{
            .extent = {.width = 1, .height = 1},
            .format = format,
            .usage = vk::ImageUsageFlagBits::eSampled | vk::ImageUsageFlagBits::eTransferDst,
        };
        entry.image.create(context_, desc);
        entry.image.set_data(rgba.data(), rgba.size());
        entry.index = context_->get_descriptor_manager().add_texture(entry.image.view());
    }

    void DefaultImages::release(Entry &entry) const {
        context_->get_descriptor_manager().remove_texture(entry.index);
        entry.image.destroy();
    }

    void MaterialLibrary::create(Context *ctx) {
        context_ = ctx;
        default_images_.create(ctx);

        // a mesh with no material
        default_material_.base_color_texture = default_images_.base_color();
        default_material_.metallic_roughness_texture = default_images_.metallic_roughness();
        default_material_.normal_texture = default_images_.normal();
        default_material_.occlusion_texture = default_images_.occlusion();
        default_material_.emissive_texture = default_images_.emissive();
    }

    void MaterialLibrary::destroy() {
        if (!context_) {
            return;
        }

        for (SceneEntry &entry: scenes_) {
            release(entry);
        }
        scenes_.clear();

        default_images_.destroy();
        context_ = nullptr;
    }

    SceneID MaterialLibrary::add_scene(const Scene &scene) {
        const auto id = static_cast<SceneID>(scenes_.size());
        SceneEntry &entry = scenes_.emplace_back();
        entry.alive = true;
        entry.materials.reserve(scene.materials.size());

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
            material.base_color_texture = texture_index(entry, scene, src.base_color_image, true, default_images_.base_color());
            material.metallic_roughness_texture = texture_index(entry, scene, src.metallic_roughness_image, false, default_images_.metallic_roughness());
            material.normal_texture = texture_index(entry, scene, src.normal_image, false, default_images_.normal());
            material.occlusion_texture = texture_index(entry, scene, src.occlusion_image, false, default_images_.occlusion());
            material.emissive_texture = texture_index(entry, scene, src.emissive_image, true, default_images_.emissive());

            material.double_sided = src.double_sided ? 1u : 0u;

            entry.materials.push_back(material);
        }

        return id;
    }

    void MaterialLibrary::remove_scene(const SceneID id) {
        assert(id < scenes_.size());
        release(scenes_[id]);
    }

    const GPUMaterial &MaterialLibrary::get(const SceneID id, const int material_index) const {
        assert(id < scenes_.size() && scenes_[id].alive && "scene was removed or never added");

        if (id >= scenes_.size() || !scenes_[id].alive) {
            return default_material_;
        }

        const SceneEntry &entry = scenes_[id];
        if (material_index < 0 || static_cast<std::size_t>(material_index) >= entry.materials.size()) {
            return default_material_;
        }
        return entry.materials[static_cast<std::size_t>(material_index)];
    }

    std::uint32_t MaterialLibrary::texture_index(SceneEntry &entry,
                                                 const Scene &scene,
                                                 const int image_index,
                                                 const bool srgb,
                                                 const std::uint32_t fallback) const {
        if (image_index < 0 || static_cast<std::size_t>(image_index) >= scene.images.size()) {
            return fallback;
        }

        const ImageData &data = scene.images[static_cast<std::size_t>(image_index)];
        if (data.width == 0 || data.height == 0 || data.pixels.empty()) {
            return fallback;
        }

        // already uploaded in this format by another material of this scene
        const auto key = std::make_pair(image_index, srgb);
        if (const auto found = entry.cache.find(key); found != entry.cache.end()) {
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
        entry.textures.push_back(std::move(texture));
        entry.cache.emplace(key, index);
        return index;
    }

    void MaterialLibrary::release(SceneEntry &entry) const {
        if (!entry.alive) {
            return;
        }

        auto &table = context_->get_descriptor_manager();
        for (Texture &texture: entry.textures) {
            table.remove_texture(texture.index);
            texture.image.destroy();
        }

        entry.textures.clear();
        entry.cache.clear();
        entry.materials.clear();
        entry.alive = false;
    }
}
