#pragma once

#include <filesystem>
#include <vector>

#include <glm/glm.hpp>

#include "LDVimage.hpp"

namespace lets {
    struct Vertex {
        glm::vec3 pos;
        glm::vec3 normal;
        glm::vec3 color;
        glm::vec2 texCoord;
    };

    struct MeshData {
        std::vector<Vertex> vertices;
        std::vector<std::uint32_t> indices;
        int material_index{-1};
    };

    struct Material {
        int base_color_image{-1};
    };

    struct Scene {
        std::vector<MeshData> meshes;
        std::vector<Material> materials;
        std::vector<ImageData> images;
    };

    Scene load_gltf_scene(const std::filesystem::path &path);
}
