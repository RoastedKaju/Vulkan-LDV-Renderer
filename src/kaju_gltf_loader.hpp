#pragma once

#include <kaju_config.h>

#include <glm/glm.hpp>

#include <filesystem>
#include <vector>
#include <cstdint>

namespace kaju
{
    struct MeshData
    {
        std::vector<Vertex> vertices;
        std::vector<uint32_t> indices;
        int material_index{-1};
    };

    struct GltfScene
    {
        std::vector<MeshData> meshes;
    };

    GltfScene load_gltf(const std::filesystem::path &path);

} // namespace kaju
