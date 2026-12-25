#pragma once

#include <vulkan/vulkan.hpp>

#include <filesystem>
#include <vector>

namespace lets {
    class Context;

    class Shader {
    public:
        void create(Context *ctx, const std::filesystem::path &path);

        void destroy() const;

        [[nodiscard]] vk::ShaderModule get_module() const { return module_; }

    private:
        Context *context_{nullptr};
        vk::ShaderModule module_{nullptr};
    };

    enum class BlendMode { None, Alpha, Additive };

    struct PipelineDesc {
        vk::ShaderModule shader_module{nullptr};
        const char *vertex_entry{"vsMain"};
        const char *fragment_entry{"fsMain"};

        // bindings
        std::vector<vk::VertexInputBindingDescription> vertex_bindings;
        std::vector<vk::VertexInputAttributeDescription> vertex_attributes;

        // attachments
        std::vector<vk::Format> color_formats;
        vk::Format depth_format{vk::Format::eUndefined};

        // input assembly
        vk::PrimitiveTopology topology{vk::PrimitiveTopology::eTriangleList};

        // rasterization
        vk::PolygonMode polygon_mode{vk::PolygonMode::eFill};
        // vk::CullModeFlags cull_mode{vk::CullModeFlagBits::eNone}; // added as dynamic state
        vk::FrontFace front_face{vk::FrontFace::eCounterClockwise};
        float line_width{1.0f};
        vk::SampleCountFlagBits samples{vk::SampleCountFlagBits::e1};

        // depth
        bool depth_test{false};
        bool depth_write{false};
        vk::CompareOp depth_compare{vk::CompareOp::eGreater};

        float depth_bias_constant{0.0f};
        float depth_bias_slope{0.0f};

        // color blend, applied to every color attachment
        BlendMode blend{BlendMode::None};

        // layout
        std::vector<vk::DescriptorSetLayout> set_layouts;
        std::uint32_t push_constant_size{0};
        vk::ShaderStageFlags push_constant_stages{vk::ShaderStageFlagBits::eVertex | vk::ShaderStageFlagBits::eFragment};
    };

    class Pipeline {
    public:
        void create(Context *ctx, const PipelineDesc &desc);

        void destroy();

        void bind(vk::CommandBuffer cmd) const;

        template<typename T>
        void push(const vk::CommandBuffer cmd, const T &data) const {
            cmd.pushConstants<T>(layout_, push_stages_, 0, data);
        }

        [[nodiscard]] vk::Pipeline get_pipeline() const { return pipeline_; }
        [[nodiscard]] vk::PipelineLayout get_layout() const { return layout_; }

    private:
        Context *context_{nullptr};
        vk::Pipeline pipeline_{nullptr};
        vk::PipelineLayout layout_{nullptr};
        vk::ShaderStageFlags push_stages_{};

        bool has_set_layouts_{false};
    };
}
