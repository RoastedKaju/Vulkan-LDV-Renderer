#pragma once

#include <glm/glm.hpp>

#include <map>
#include <utility>
#include <vector>

#include "LDVgltf.hpp"
#include "LDVimage.hpp"

namespace lets {
    class Context;

    // ==========================================
    // DEFAULT IMAGE FALLBACKS
    // ==========================================

    /**
     *   slot                  value             format
     *   base color            white             sRGB
     *   emissive              black             sRGB
     *   metallic-roughness    white             UNORM
     *   occlusion             white             UNORM
     *   normal                flat (128,128,255) UNORM
     */
    class DefaultImages {
    public:
        void create(Context *ctx);

        void destroy();

        [[nodiscard]] std::uint32_t base_color() const { return white_srgb_.index; }
        [[nodiscard]] std::uint32_t emissive() const { return black_srgb_.index; }
        [[nodiscard]] std::uint32_t metallic_roughness() const { return white_linear_.index; }
        [[nodiscard]] std::uint32_t occlusion() const { return white_linear_.index; }
        [[nodiscard]] std::uint32_t normal() const { return flat_normal_.index; }

    private:
        struct Entry {
            Image image;
            std::uint32_t index{0};
        };

        void make(Entry &entry, vk::Format format, const std::array<std::uint8_t, 4> &rgba) const;

        void release(Entry &entry) const;

        Context *context_{nullptr};
        Entry white_srgb_; // base color
        Entry black_srgb_; // emissive
        Entry white_linear_; // metallic-roughness, occlusion
        Entry flat_normal_; // normal
    };

    /**
     * What a shader needs for one material. Small enough to go straight into push constants.
     * Mirror this layout in Slang. Every slot always holds a valid bindless index or the fallback from DefaultImages.
     */
    struct GPUMaterial {
        glm::vec4 base_color_factor{1.0f};
        glm::vec4 emissive_factor{0.0f};
        float metallic_factor{1.0f};
        float roughness_factor{1.0f};
        float normal_scale{1.0f};
        float occlusion_strength{1.0f};
        float alpha_cutoff{0.5f};
        std::uint32_t alpha_mode{0}; // AlphaMode
        std::uint32_t base_color_texture{0};
        std::uint32_t metallic_roughness_texture{0};
        std::uint32_t normal_texture{0};
        std::uint32_t occlusion_texture{0};
        std::uint32_t emissive_texture{0};
        std::uint32_t double_sided{0};
    };

    static_assert(sizeof(GPUMaterial) == 80, "GPUMaterial must stay in sync with the shader");

    // Handle for a scene added to the MaterialLibrary. Ids are never reused.
    using SceneID = std::uint32_t;

    /**
     * Creates every texture of a scene once, shared by all meshes that use it.
     * In the format its slot needs, and builds the GpuMaterial for each glTF material.
     */
    class MaterialLibrary {
    public:
        void create(Context *ctx);

        void destroy();

        // Uploads the scene's textures and builds its materials.
        [[nodiscard]] SceneID add_scene(const Scene &scene);

        // GPU must be idle. Frees that scene's textures. Its id becomes invalid.
        void remove_scene(SceneID id);

        [[nodiscard]] const GPUMaterial &get(SceneID id, int material_index) const;

        [[nodiscard]] const DefaultImages &defaults() const { return default_images_; }

    private:
        struct Texture {
            Image image;
            std::uint32_t index{0};
        };

        struct SceneEntry {
            SceneEntry() = default;
            SceneEntry(const SceneEntry &) = delete;
            SceneEntry &operator=(const SceneEntry &) = delete;
            SceneEntry(SceneEntry &&) noexcept = default;
            SceneEntry &operator=(SceneEntry &&) noexcept = default;

            bool alive{false};
            std::vector<GPUMaterial> materials;
            std::vector<Texture> textures;
            std::map<std::pair<int, bool>, std::uint32_t> cache; // (local image, srgb) -> bindless index
        };

        std::uint32_t texture_index(SceneEntry &entry, const Scene &scene, int image_index, bool srgb, std::uint32_t fallback) const;

        void release(SceneEntry &entry) const;

        Context *context_{nullptr};
        DefaultImages default_images_{};
        GPUMaterial default_material_;
        std::vector<SceneEntry> scenes_;
    };
}
