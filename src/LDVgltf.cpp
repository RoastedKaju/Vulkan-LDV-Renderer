#include "LDVgltf.hpp"

#include <cgltf.h>
#include <stb_image.h>

#include <stdexcept>
#include <string>

namespace lets {
    namespace {
        void check_gltf_result(const cgltf_result result, const char *what) {
            if (result != cgltf_result_success) {
                throw std::runtime_error(std::string("cgltf failed: ") + what);
            }
        }

        std::vector<float> unpack_gltf_accessor(const cgltf_accessor *accessor) {
            const cgltf_size components = cgltf_num_components(accessor->type);
            std::vector<float> out(accessor->count * components);
            cgltf_accessor_unpack_floats(accessor, out.data(), out.size());
            return out;
        }

        MeshData load_gltf_primitive(const cgltf_data *data, const cgltf_primitive &prim) {
            MeshData mesh;

            const cgltf_accessor *positions = nullptr;
            const cgltf_accessor *colors = nullptr;
            const cgltf_accessor *normals = nullptr;
            const cgltf_accessor *uvs = nullptr;

            for (cgltf_size i = 0; i < prim.attributes_count; ++i) {
                const cgltf_attribute &attr = prim.attributes[i];
                if (attr.type == cgltf_attribute_type_position) {
                    positions = attr.data;
                } else if (attr.type == cgltf_attribute_type_normal) {
                    normals = attr.data;
                } else if (attr.type == cgltf_attribute_type_color) {
                    colors = attr.data;
                } else if (attr.type == cgltf_attribute_type_texcoord && attr.index == 0) {
                    uvs = attr.data;
                }
            }

            if (!positions) {
                throw std::runtime_error("glTF primitive has no POSITION attribute");
            }

            // vertices
            mesh.vertices.resize(positions->count);

            std::vector<float> pos = unpack_gltf_accessor(positions);
            for (size_t i = 0; i < mesh.vertices.size(); ++i) {
                mesh.vertices[i].pos = {pos[i * 3], pos[i * 3 + 1], pos[i * 3 + 2]};
            }

            if (normals) {
                std::vector<float> n = unpack_gltf_accessor(normals);
                for (size_t i = 0; i < mesh.vertices.size(); ++i) {
                    mesh.vertices[i].normal = {n[i * 3], n[i * 3 + 1], n[i * 3 + 2]};
                }
            } else {
                for (Vertex &v: mesh.vertices) {
                    v.normal = {0.0f, 0.0f, 1.0f};
                }
            }

            if (colors) {
                std::vector<float> c = unpack_gltf_accessor(colors);
                for (size_t i = 0; i < mesh.vertices.size(); ++i) {
                    mesh.vertices[i].color = {c[i * 3], c[i * 3 + 1], c[i * 3 + 2]};
                }
            } else {
                for (Vertex &v: mesh.vertices) {
                    v.color = {1.0f, 1.0f, 1.0f};
                }
            }

            if (uvs) {
                std::vector<float> t = unpack_gltf_accessor(uvs);
                for (size_t i = 0; i < mesh.vertices.size(); ++i) {
                    mesh.vertices[i].texCoord = {t[i * 2], t[i * 2 + 1]};
                }
            }

            // indices
            if (prim.indices) {
                mesh.indices.resize(prim.indices->count);
                for (cgltf_size i = 0; i < prim.indices->count; ++i) {
                    mesh.indices[i] = static_cast<uint32_t>(cgltf_accessor_read_index(prim.indices, i));
                }
            } else {
                mesh.indices.resize(mesh.vertices.size());
                for (size_t i = 0; i < mesh.indices.size(); ++i) {
                    mesh.indices[i] = static_cast<uint32_t>(i);
                }
            }

            if (prim.material) {
                mesh.material_index = static_cast<int>(cgltf_material_index(data, prim.material));
            }

            return mesh;
        }

        ImageData load_gltf_image(const cgltf_image &image, const std::filesystem::path &base_dir) {
            int w = 0, h = 0, channels = 0;
            stbi_uc *pixels = nullptr;

            if (image.buffer_view) {
                const uint8_t *bytes = static_cast<const uint8_t *>(image.buffer_view->buffer->data) + image.buffer_view->offset;
                pixels = stbi_load_from_memory(bytes, static_cast<int>(image.buffer_view->size), &w, &h, &channels, STBI_rgb_alpha);
            } else if (image.uri) {
                const std::string file = (base_dir / image.uri).string();
                pixels = stbi_load(file.c_str(), &w, &h, &channels, STBI_rgb_alpha);
            }

            if (!pixels) {
                throw std::runtime_error("failed to decode glTF image");
            }

            ImageData result;
            result.width = static_cast<uint32_t>(w);
            result.height = static_cast<uint32_t>(h);
            result.pixels.assign(pixels, pixels + static_cast<size_t>(w) * h * 4);
            stbi_image_free(pixels);
            return result;
        }
    }

    Scene load_gltf_scene(const std::filesystem::path &path) {
        const std::string path_string = path.string();

        constexpr cgltf_options options{};
        cgltf_data *data = nullptr;

        // parse file
        check_gltf_result(cgltf_parse_file(&options, path_string.c_str(), &data), "parse_file");

        // load buffers
        check_gltf_result(cgltf_load_buffers(&options, data, path_string.c_str()), "load_buffers");
        check_gltf_result(cgltf_validate(data), "validate");

        Scene scene;

        // meshes
        for (cgltf_size m = 0; m < data->meshes_count; ++m) {
            const cgltf_mesh &mesh = data->meshes[m];
            for (cgltf_size p = 0; p < mesh.primitives_count; ++p) {
                const cgltf_primitive &prim = mesh.primitives[p];
                if (prim.type != cgltf_primitive_type_triangles) {
                    continue;
                }

                scene.meshes.push_back(load_gltf_primitive(data, prim));
            }
        }

        // materials
        for (cgltf_size i = 0; i < data->materials_count; ++i) {
            const cgltf_material &src = data->materials[i];
            Material material;

            if (src.has_pbr_metallic_roughness) {
                const cgltf_texture *tex = src.pbr_metallic_roughness.base_color_texture.texture;
                if (tex && tex->image) {
                    material.base_color_image = static_cast<int>(cgltf_image_index(data, tex->image));
                }
            }

            scene.materials.push_back(material);
        }

        // images
        for (cgltf_size i = 0; i < data->images_count; ++i) {
            scene.images.push_back(load_gltf_image(data->images[i], path.parent_path()));
        }

        // free data
        cgltf_free(data);

        return scene;
    }
}
