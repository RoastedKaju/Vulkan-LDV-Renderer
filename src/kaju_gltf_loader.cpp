#include <kaju_gltf_loader.hpp>

#include <cgltf.h>

namespace kaju
{
    static void check_gltf_result(cgltf_result result, const char *what)
    {
        if (result != cgltf_result_success)
        {
            throw std::runtime_error(std::string("cgltf failed: ") + what);
        }
    }

    // reads an accessor into flat float array
    static std::vector<float> unpack_gltf_accessor(const cgltf_accessor *accessor)
    {
        cgltf_size components = cgltf_num_components(accessor->type);
        std::vector<float> out(accessor->count * components);
        cgltf_accessor_unpack_floats(accessor, out.data(), out.size());
        return out;
    }

    static MeshData load_gltf_primitive(const cgltf_data *data, const cgltf_primitive &prim)
    {
        MeshData mesh;

        const cgltf_accessor *positions = nullptr;
        const cgltf_accessor *normals = nullptr;
        const cgltf_accessor *uvs = nullptr;

        for (cgltf_size i = 0; i < prim.attributes_count; ++i)
        {
            const cgltf_attribute &attr = prim.attributes[i];
            if (attr.type == cgltf_attribute_type_position)
            {
                positions = attr.data;
            }
            else if (attr.type == cgltf_attribute_type_normal)
            {
                normals = attr.data;
            }
            else if (attr.type == cgltf_attribute_type_texcoord && attr.index == 0)
            {
                uvs = attr.data;
            }
        }

        if (!positions)
        {
            throw std::runtime_error("glTF primitive has no POSITION attribute");
        }

        // vertices
        mesh.vertices.resize(positions->count);

        std::vector<float> pos = unpack_gltf_accessor(positions);
        for (size_t i = 0; i < mesh.vertices.size(); ++i)
        {
            mesh.vertices[i].position = {pos[i * 3], pos[i * 3 + 1], pos[i * 3 + 2]};
        }

        if (normals)
        {
            std::vector<float> n = unpack_gltf_accessor(normals);
            for (size_t i = 0; i < mesh.vertices.size(); ++i)
            {
                mesh.vertices[i].normal = {n[i * 3], n[i * 3 + 1], n[i * 3 + 2]};
            }
        }
        else
        {
            for (Vertex &v : mesh.vertices)
            {
                v.normal = {0.0f, 0.0f, 1.0f};
            }
        }

        if (uvs)
        {
            std::vector<float> t = unpack_gltf_accessor(uvs);
            for (size_t i = 0; i < mesh.vertices.size(); ++i)
            {
                mesh.vertices[i].uv = {t[i * 2], t[i * 2 + 1]};
            }
        }

        // indices
        if (prim.indices)
        {
            mesh.indices.resize(prim.indices->count);
            for (cgltf_size i = 0; i < prim.indices->count; ++i)
            {
                mesh.indices[i] = static_cast<uint32_t>(cgltf_accessor_read_index(prim.indices, i));
            }
        }
        else
        {
            mesh.indices.resize(mesh.vertices.size());
            for (size_t i = 0; i < mesh.indices.size(); ++i)
            {
                mesh.indices[i] = static_cast<uint32_t>(i);
            }
        }

        if (prim.material)
        {
            mesh.material_index = static_cast<int>(cgltf_material_index(data, prim.material));
        }

        return mesh;
    }

    GltfScene load_gltf(const std::filesystem::path &path)
    {
        std::string path_string = path.string();

        cgltf_options options{};
        cgltf_data *data = nullptr;

        // parse file
        check_gltf_result(cgltf_parse_file(&options, path_string.c_str(), &data), "parse_file");

        // load buffers
        check_gltf_result(cgltf_load_buffers(&options, data, path_string.c_str()), "load_buffers");
        check_gltf_result(cgltf_validate(data), "validate");

        GltfScene scene;

        for (cgltf_size m = 0; m < data->meshes_count; ++m)
        {
            const cgltf_mesh &mesh = data->meshes[m];
            for (cgltf_size p = 0; p < mesh.primitives_count; ++p)
            {
                const cgltf_primitive &prim = mesh.primitives[p];
                if (prim.type != cgltf_primitive_type_triangles)
                {
                    continue;
                }

                scene.meshes.push_back(load_gltf_primitive(data, prim));
            }
        }

        // free data
        cgltf_free(data);

        return scene;
    }

} // namespace kaju
