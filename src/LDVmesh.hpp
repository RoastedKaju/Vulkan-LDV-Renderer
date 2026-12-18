#pragma once

#include <vulkan/vulkan.hpp>

#include "LDVgltf.hpp"
#include "LDVimage.hpp"
#include "LDVbuffer.hpp"

namespace lets {
    class Context;

    class Mesh {
    public:
        void create(Context *ctx, const MeshData &mesh);

        void destroy();

        [[nodiscard]] int get_material_index() const { return material_index_; }
        [[nodiscard]] const Buffer &get_vertex_buffer() const { return vertex_buffer_; }
        [[nodiscard]] const Buffer &get_index_buffer() const { return index_buffer_; }
        [[nodiscard]] std::uint32_t get_vertex_count() const { return vertex_count_; }
        [[nodiscard]] std::uint32_t get_index_count() const { return index_count_; }

    private:
        Context *context_{nullptr};

        std::uint32_t vertex_count_{0};
        std::size_t vertex_bytes_{0};
        std::uint32_t index_count_{0};
        std::size_t index_bytes_{0};

        Buffer vertex_buffer_;
        Buffer index_buffer_;

        int material_index_{-1};
    };
}
