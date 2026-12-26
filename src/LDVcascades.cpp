#include "LDVcascades.hpp"

#include <algorithm>
#include <cmath>

#include "LDVcamera.hpp"
#include "LDVcontext.hpp"

namespace lets {
    void CascadedShadowMap::create(Context *ctx, const CascadedShadowDesc &desc) {
        context_ = ctx;
        desc_ = desc;

        constexpr SamplerDesc sampler_desc{
            .mipmap_mode = vk::SamplerMipmapMode::eNearest,
            .address_mode = vk::SamplerAddressMode::eClampToBorder,
            .max_lod = 0.0f,
            .compare_enable = true,
            .compare_op = vk::CompareOp::eGreaterOrEqual,
            .border_color = vk::BorderColor::eFloatOpaqueBlack,
        };

        sampler_.create(ctx, sampler_desc);
        sampler_index_ = ctx->get_descriptor_manager().add_sampler(sampler_.handle());

        for (std::uint32_t i = 0; i < cascade_count; ++i) {
            RenderTargetDesc target_desc{
                .depth_format = vk::Format::eD32Sfloat,
                .extent = {.width = desc.resolution, .height = desc.resolution},
                .sampled_depth = true,
            };
            targets_[i].create(ctx, target_desc);
        }

        Shader shader{};
        shader.create(ctx, desc.shader_path);

        const PipelineDesc pipeline_desc{
            .shader_module = shader.get_module(),
            .fragment_entry = nullptr,
            .vertex_bindings = Vertex::bindings(),
            .vertex_attributes = {Vertex::attributes()[0]},
            .depth_format = vk::Format::eD32Sfloat,
            .depth_test = true,
            .depth_write = true,
            .depth_bias_constant = desc.depth_bias_constant,
            .depth_bias_slope = desc.depth_bias_slope,
            .push_constant_size = sizeof(Push),
        };

        pipeline_.create(ctx, pipeline_desc);

        shader.destroy();
    }

    void CascadedShadowMap::destroy() {
        pipeline_.destroy();
        for (auto &target: targets_) {
            target.destroy();
        }
        context_->get_descriptor_manager().remove_sampler(sampler_index_);
        sampler_.destroy();
    }

    void CascadedShadowMap::update(const Camera &camera, const float aspect, const glm::vec3 &sun_dir) {
        const float tan_y = std::tan(glm::radians(camera.fov()) * 0.5f);
        const float tan_x = tan_y * aspect;
        const glm::vec3 up = std::abs(sun_dir.z) < 0.99f ? glm::vec3(0, 0, 1) : glm::vec3(0, 1, 0);

        float slice_near = camera.near_plane();

        for (std::uint32_t i = 0; i < cascade_count; ++i) {
            const float p = static_cast<float>(i + 1) / cascade_count;
            const float log_split = desc_.log_near * std::pow(desc_.shadow_distance / desc_.log_near, p);
            const float uni_split = desc_.log_near + (desc_.shadow_distance - desc_.log_near) * p;
            const float slice_far = glm::mix(uni_split, log_split, desc_.lambda);

            std::array<glm::vec3, 8> corners{};
            std::size_t c = 0;
            for (const float d: {slice_near, slice_far}) {
                for (const float x: {-1.0f, 1.0f}) {
                    for (const float y: {-1.0f, 1.0f}) {
                        corners[c++] = camera.position() + camera.forward() * d + camera.right() * (x * d * tan_x) + camera.up() * (y * d * tan_y);
                    }
                }
            }

            glm::vec3 center(0.0f);
            for (const auto &corner: corners) center += corner;
            center /= 8.0f;

            float radius = 0.0f;
            for (const auto &corner: corners) radius = std::max(radius, glm::length(corner - center));
            radius = std::ceil(radius);

            // snap the center to whole texels in light space
            const float texel = 2.0f * radius / static_cast<float>(desc_.resolution);
            const glm::mat4 light_rotation = glm::lookAt(glm::vec3(0.0f), -sun_dir, up);

            auto light_center = glm::vec3(light_rotation * glm::vec4(center, 1.0f));
            light_center.x = std::floor(light_center.x / texel) * texel;
            light_center.y = std::floor(light_center.y / texel) * texel;

            center = glm::vec3(glm::inverse(light_rotation) * glm::vec4(light_center, 1.0f));

            const glm::mat4 view = glm::lookAt(center + sun_dir * (radius + desc_.caster_distance), center, up);
            const glm::mat4 proj = glm::orthoRH_ZO(-radius, radius, -radius, radius, 2.0f * radius + desc_.caster_distance, 0.0f);

            data_.view_proj[i] = proj * view;
            data_.splits[static_cast<int>(i)] = slice_far;
            data_.depth_textures[static_cast<int>(i)] = targets_[i].depth_index();
            slice_near = slice_far;
        }
        data_.info = glm::uvec4(sampler_index_, desc_.resolution, 0, 0);
    }

    void CascadedShadowMap::render(Renderer &renderer, const std::span<const ShadowCaster> casters) {
        for (std::uint32_t i = 0; i < cascade_count; ++i) {
            renderer.begin_pass(targets_[i], {.store_depth = true});
            const vk::CommandBuffer cmd = renderer.cmd();
            pipeline_.bind(cmd);
            cmd.setCullMode(vk::CullModeFlagBits::eNone);

            for (const auto &[mesh, model]: casters) {
                pipeline_.push(cmd, Push{.light_view_proj = data_.view_proj[i], .model = model});
                cmd.bindVertexBuffers(0, mesh->get_vertex_buffer().handle(), vk::DeviceSize{0});
                cmd.bindIndexBuffer(mesh->get_index_buffer().handle(), 0, vk::IndexType::eUint32);
                cmd.drawIndexed(mesh->get_index_count(), 1, 0, 0, 0);
            }
            renderer.end_pass();
        }
    }
}
