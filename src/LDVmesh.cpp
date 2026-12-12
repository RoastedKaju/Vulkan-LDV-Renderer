#include "LDVmesh.hpp"

#include "LDVcontext.hpp"
#include "LDVdescriptor.hpp"

namespace lets {
    void Mesh::create(Context *ctx, const Scene &scene, const MeshData &mesh) {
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

        // get material and image data
        const auto &material = scene.materials.at(mesh.material_index);
        const auto &base_color_data = scene.images.at(material.base_color_image);

        // create base color texture
        const ImageDesc base_color_desc{
            .extent = {.width = base_color_data.width, .height = base_color_data.height},
            .format = vk::Format::eR8G8B8A8Srgb,
            .usage = vk::ImageUsageFlagBits::eSampled | vk::ImageUsageFlagBits::eTransferDst,
            .mip_levels = mip_levels(base_color_data.width, base_color_data.height),
        };
        base_color_.create(context_, base_color_desc);
        base_color_.set_data(base_color_data.pixels.data(), base_color_data.pixels.size());
        base_color_index_ = context_->get_descriptor_manager().add_texture(base_color_.view());
    }

    void Mesh::destroy() {
        base_color_.destroy();
        context_->get_descriptor_manager().remove_texture(base_color_index_);

        index_buffer_.destroy();
        vertex_buffer_.destroy();

        vertex_count_ = 0;
        vertex_bytes_ = 0;
        index_count_ = 0;
        index_bytes_ = 0;
    }
}
