#pragma once

#include <glm/glm.hpp>

#include <array>
#include <filesystem>
#include <span>

#include "LDVimage.hpp"
#include "LDVpipeline.hpp"
#include "LDVrenderer.hpp"
#include "LDVmesh.hpp"

namespace lets {
    class Context;
    class Camera;

    constexpr std::uint32_t cascade_count = 4;

    // must match CascadeData in cascades.slang
    struct CascadeData {
        std::array<glm::mat4, cascade_count> view_proj;
        glm::vec4 splits; // far view depth of each cascade
        glm::uvec4 depth_textures;
        glm::uvec4 info; // x = comparison sampler
    };

    struct ShadowCaster {
        const Mesh *mesh{nullptr};
        glm::mat4 model{1.0f};
    };

    struct CascadedShadowDesc {
        std::uint32_t resolution{2048};
        float shadow_distance{600.0f};
        float lambda{0.75f}; // 0 = uniform splits, 1 = logarithmic
        float log_near{1.0f};
        float caster_distance{1000.0f};
        float depth_bias_constant{-1.0f};
        float depth_bias_slope{-2.0f};
        std::filesystem::path shader_path{"shaders/shadow.spv"};
    };

    class CascadedShadowMap {
    public:
        void create(Context *ctx, const CascadedShadowDesc &desc = {});

        void destroy();

        // call before uploading frame data
        void update(const Camera &camera, float aspect, const glm::vec3 &sun_dir);

        // call between begin_frame and the scene pass
        void render(Renderer &renderer, std::span<const ShadowCaster> casters);

        [[nodiscard]] const CascadeData &data() const { return data_; }

    private:
        struct Push {
            glm::mat4 light_view_proj;
            glm::mat4 model;
        };

        Context *context_{nullptr};
        CascadedShadowDesc desc_{};
        CascadeData data_{};
        std::array<RenderTarget, cascade_count> targets_;
        Pipeline pipeline_{};
        Sampler sampler_{};
        std::uint32_t sampler_index_{0};
    };
}
