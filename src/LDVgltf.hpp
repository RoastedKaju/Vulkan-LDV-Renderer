#pragma once

#include <glm/glm.hpp>

#include <filesystem>
#include <vector>

#include "LDVimage.hpp"

namespace lets {
    struct Vertex {
        glm::vec3 pos{0.0f};
        glm::vec3 normal{0.0f, 0.0f, 1.0f};
        glm::vec4 tangent{0.0f};
        glm::vec4 color{1.0f};
        glm::vec2 texCoord{0.0f};

        static std::vector<vk::VertexInputBindingDescription> bindings() {
            return {{.binding = 0, .stride = sizeof(Vertex), .inputRate = vk::VertexInputRate::eVertex}};
        }

        static std::vector<vk::VertexInputAttributeDescription> attributes() {
            return {
                {.location = 0, .binding = 0, .format = vk::Format::eR32G32B32Sfloat, .offset = offsetof(Vertex, pos)},
                {.location = 1, .binding = 0, .format = vk::Format::eR32G32B32Sfloat, .offset = offsetof(Vertex, normal)},
                {.location = 2, .binding = 0, .format = vk::Format::eR32G32B32A32Sfloat, .offset = offsetof(Vertex, color)},
                {.location = 3, .binding = 0, .format = vk::Format::eR32G32Sfloat, .offset = offsetof(Vertex, texCoord)},
                {.location = 4, .binding = 0, .format = vk::Format::eR32G32B32A32Sfloat, .offset = offsetof(Vertex, tangent)},
            };
        }
    };

    struct MeshData {
        std::vector<Vertex> vertices;
        std::vector<std::uint32_t> indices;
        int material_index{-1};
    };

    enum class AlphaMode : std::uint32_t {
        Opaque = 0,
        Mask = 1,
        Blend = 2,
    };

    // CPU side glTF material. Image indices point into Scene::images, -1 = no texture
    struct Material {
        glm::vec4 base_color_factor{1.0f};
        int base_color_image{-1}; // sRGB

        float metallic_factor{1.0f};
        float roughness_factor{1.0f};
        int metallic_roughness_image{-1}; // linear, G = roughness, B = metallic

        int normal_image{-1}; // linear
        float normal_scale{1.0f};

        int occlusion_image{-1}; // linear, R channel
        float occlusion_strength{1.0f};

        int emissive_image{-1}; // sRGB
        glm::vec3 emissive_factor{0.0f};

        AlphaMode alpha_mode{AlphaMode::Opaque};
        float alpha_cutoff{0.5f};
        bool double_sided{false};
    };

    struct Scene {
        std::vector<MeshData> meshes;
        std::vector<Material> materials;
        std::vector<ImageData> images;
    };

    Scene load_gltf_scene(const std::filesystem::path &path);
}
