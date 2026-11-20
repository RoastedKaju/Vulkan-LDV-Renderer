#pragma once

#include <vulkan/vulkan.hpp>

#include <vector>
#include <deque>

namespace kaju
{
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

            void add_shader(vk::ShaderStageFlagBits stage_flag, vk::ShaderModule module, const std::string &name);

            bool build_pipeline();

            DeviceManager *get_device_manager() const { return device_manager_; }
            const std::vector<vk::PipelineShaderStageCreateInfo> &get_shader_stages() const { return shader_stages_; }
            const std::vector<vk::DynamicState> &get_dynamic_states() const { return dynamic_states_; }
            vk::PipelineLayout get_pipeline_layout() const { return pipeline_layout_; }
            vk::Pipeline get_pipeline() const { return pipeline_; }

        private:
            DeviceManager *device_manager_;

            std::deque<std::string> shader_entry_names_;
            std::vector<vk::PipelineShaderStageCreateInfo> shader_stages_;
            std::vector<vk::DynamicState> dynamic_states_;
            vk::PipelineLayout pipeline_layout_;
            vk::Pipeline pipeline_;
        };
    } // namespace raii

    std::vector<char> read_bytes_from_file(const std::string &file_name);

    vk::ShaderModule create_shader_module(vk::Device device, const std::vector<char> &code);

    void destroy_shader_module(vk::Device device, vk::ShaderModule module);

    void destroy_pipeline(vk::Device device, vk::Pipeline pipeline);

    void destroy_pipeline_layout(vk::Device device, vk::PipelineLayout layout);

} // namespace kaju