#pragma once

#include <kaju_config.h>
#include <kaju_image.h>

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

    struct GltfMaterial
    {
        int base_color_image{-1};
    };

    struct GltfScene
    {
        std::vector<MeshData> meshes;
        std::vector<GltfMaterial> materials;
        std::vector<ImageData> images;
    };

    GltfScene load_gltf(const std::filesystem::path &path);

} // namespace kaju
