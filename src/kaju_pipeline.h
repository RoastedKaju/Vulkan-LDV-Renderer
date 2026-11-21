#pragma once

#include <vulkan/vulkan.hpp>

#include <vector>
#include <deque>

namespace kaju
{
    struct ShaderCreationStruct
    {
        vk::ShaderStageFlagBits stage;
        vk::ShaderModule module;
        std::string entry;
    };

    struct PipelineCreationStruct
    {
        std::vector<vk::VertexInputBindingDescription> vertex_bindings;
        std::vector<vk::VertexInputAttributeDescription> vertex_attributes;

        vk::PrimitiveTopology topology = vk::PrimitiveTopology::eTriangleList;
        vk::PolygonMode polygon_mode = vk::PolygonMode::eFill;
        vk::CullModeFlags cull_mode = vk::CullModeFlagBits::eBack;
        vk::FrontFace front_face = vk::FrontFace::eCounterClockwise;
        float line_width = 1.0f;
        vk::SampleCountFlagBits samples = vk::SampleCountFlagBits::e1;

        bool depth_test = false;
        bool depth_write = false;
        vk::CompareOp depth_compare = vk::CompareOp::eLess;
        vk::Format depth_format = vk::Format::eUndefined;

        std::vector<vk::Format> color_formats = {vk::Format::eB8G8R8A8Srgb};
        std::vector<vk::PipelineColorBlendAttachmentState> blend;

        std::vector<vk::DynamicState> dynamic_states = {vk::DynamicState::eViewport, vk::DynamicState::eScissor};

        std::vector<vk::DescriptorSetLayout> set_layouts;
        std::vector<vk::PushConstantRange> push_constants;
    };

    namespace raii
    {
        class DeviceManager;

        class Pipeline
        {
        public:
            Pipeline(DeviceManager &device_manager);
            ~Pipeline();

            Pipeline(const Pipeline &) = delete;
            Pipeline &operator=(const Pipeline &) = delete;

            void add_shader(const ShaderCreationStruct &creation);

            bool build_pipeline(const PipelineCreationStruct &creation);

            DeviceManager *get_device_manager() const { return device_manager_; }
            const std::vector<ShaderCreationStruct> &get_shaders() const { return shaders_; }
            vk::PipelineLayout get_pipeline_layout() const { return pipeline_layout_; }
            vk::Pipeline get_pipeline() const { return pipeline_; }

        private:
            void destroy_desc_set_layouts();
            void destroy_pipeline(vk::Device device, vk::Pipeline pipeline);
            void destroy_pipeline_layout(vk::Device device, vk::PipelineLayout layout);

            DeviceManager *device_manager_;

            std::vector<ShaderCreationStruct> shaders_;
            std::vector<vk::DescriptorSetLayout> desc_set_layouts_;
            vk::PipelineLayout pipeline_layout_;
            vk::Pipeline pipeline_;
        };
    } // namespace raii

    std::vector<char> read_bytes_from_file(const std::string &file_name);

    vk::ShaderModule create_shader_module(vk::Device device, const std::vector<char> &code);

    void destroy_shader_module(vk::Device device, vk::ShaderModule module);

    vk::PipelineColorBlendAttachmentState create_pipeline_blend_opaque();

    vk::PipelineColorBlendAttachmentState create_pipeline_blend_alpha();
} // namespace kaju