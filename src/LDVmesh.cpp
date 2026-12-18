#include "LDVmesh.hpp"

#include "LDVcontext.hpp"

namespace lets {
    void Mesh::create(Context *ctx, const MeshData &mesh) {
        context_ = ctx;

        vertex_count_ = static_cast<std::uint32_t>(mesh.vertices.size());
        vertex_bytes_ = mesh.vertices.size() * sizeof(Vertex);
        index_count_ = static_cast<std::uint32_t>(mesh.indices.size());
        index_bytes_ = mesh.indices.size() * sizeof(uint32_t);

        // vertex buffer
        const BufferDesc vert_buffer_desc{
            .size = vertex_bytes_,
            .usage = vk::BufferUsageFlagBits::eVertexBuffer,
        };
        vertex_buffer_.create(context_, vert_buffer_desc);
        vertex_buffer_.set_data(mesh.vertices.data(), vertex_bytes_);

        // index buffer
        const BufferDesc index_buffer_desc{
            .size = index_bytes_,
            .usage = vk::BufferUsageFlagBits::eIndexBuffer,
        };
        index_buffer_.create(context_, index_buffer_desc);
        index_buffer_.set_data(mesh.indices.data(), index_bytes_);

        material_index_ = mesh.material_index;
    }

    void Mesh::destroy() {
        index_buffer_.destroy();
        vertex_buffer_.destroy();

        vertex_count_ = 0;
        vertex_bytes_ = 0;
        index_count_ = 0;
        index_bytes_ = 0;

        material_index_ = -1;
    }
}
