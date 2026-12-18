#pragma once

#include <glm/glm.hpp>

#include <map>
#include <utility>
#include <vector>

#include "LDVgltf.hpp"
#include "LDVimage.hpp"

namespace lets {
    class Context;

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
        std::uint32_t padding{0};
    };

    static_assert(sizeof(GPUMaterial) == 80, "GPUMaterial must stay in sync with the shader");

    /**
     * Creates every texture of a scene once, shared by all meshes that use it.
     * In the format its slot needs, and builds the GpuMaterial for each glTF material.
     */
    class MaterialLibrary {
    public:
        void create(Context *ctx, const Scene &scene);

        void destroy();

        [[nodiscard]] const GPUMaterial &get(int material_index) const;

    private:
        struct Texture {
            Image image;
            std::uint32_t index{0};
        };

        std::uint32_t texture_index(const Scene &scene, int image_index, bool srgb, std::uint32_t fallback);

        Context *context_{nullptr};
        std::vector<GPUMaterial> materials_;
        GPUMaterial default_material_;
        std::vector<Texture> textures_;
        std::map<std::pair<int, bool>, std::uint32_t> cache_; // (image, srgb) -> bindless index
        DefaultImages default_images_{};
    };
}
