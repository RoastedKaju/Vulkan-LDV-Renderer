#include <kaju_pipeline.h>
#include <kaju_device_manager.h>

#include <iostream>
#include <fstream>
#include <string>

namespace kaju
{
    std::vector<char> read_bytes_from_file(const std::string &file_name)
    {
        std::ifstream file(file_name, std::ios::ate | std::ios::binary);
        if (!file.is_open())
        {
            std::cerr << "Failed to open file: " << file_name << std::endl;
            return {};
        }

        std::vector<char> buffer(file.tellg());
        file.seekg(0, std::ios::beg);
        file.read(buffer.data(), static_cast<std::streamsize>(buffer.size()));
        file.close();

        return buffer;
    }

    vk::ShaderModule create_shader_module(vk::Device device, const std::vector<char> &code)
    {
        vk::ShaderModuleCreateInfo create_info{
            .codeSize = code.size() * sizeof(char),
            .pCode = reinterpret_cast<const uint32_t *>(code.data()),
        };

        vk::ShaderModule shader_module = device.createShaderModule(create_info);
        if (!shader_module)
        {
            std::cerr << "Failed to create shader module\n";
        }

        std::cout << "Shader module created\n";
        return shader_module;
    }

    void destroy_shader_module(vk::Device device, vk::ShaderModule module)
    {
        if (module)
        {
            device.destroyShaderModule(module);
            std::cout << "Shader module destroyed\n";
        }
    }

    void destroy_pipeline_layout(vk::Device device, vk::PipelineLayout layout)
    {
        if (layout)
        {
            device.destroyPipelineLayout(layout);
            std::cout << "Pipeline layout destroyed\n";
        }
    }

    void destroy_pipeline(vk::Device device, vk::Pipeline pipeline)
    {
        if (pipeline)
        {
            device.destroyPipeline(pipeline);
            std::cout << "Pipeline destroyed\n";
        }
    }

    namespace raii
    {
        Pipeline::Pipeline(DeviceManager &device_manager)
        {
            device_manager_ = &device_manager;
            dynamic_states_.insert(dynamic_states_.end(), {vk::DynamicState::eViewport, vk::DynamicState::eScissor});
        }

        Pipeline::~Pipeline()
        {
            const auto device = device_manager_->get_device();

            destroy_pipeline(device, pipeline_);
            destroy_pipeline_layout(device, pipeline_layout_);
        }

        void Pipeline::add_shader(vk::ShaderStageFlagBits stage_flag, vk::ShaderModule module, const std::string &name)
        {
            const std::string &stored_name = shader_entry_names_.emplace_back(std::move(name));

            vk::PipelineShaderStageCreateInfo create_info{
                .stage = stage_flag,
                .module = module,
                .pName = stored_name.c_str(),
            };
            shader_stages_.push_back(std::move(create_info));
        }

        bool Pipeline::build_pipeline()
        {
            const auto device = device_manager_->get_device();

            auto binding_desc = Vertex::get_binding_description();
            auto attribute_desc = Vertex::get_attribute_descriptions();
            
            vk::PipelineVertexInputStateCreateInfo vertex_input_info{
                .vertexBindingDescriptionCount = 1,
                .pVertexBindingDescriptions = &binding_desc,
                .vertexAttributeDescriptionCount = (uint32_t)attribute_desc.size(),
                .pVertexAttributeDescriptions = attribute_desc.data(),
            };

            vk::PipelineInputAssemblyStateCreateInfo input_assembly_info{
                .topology = vk::PrimitiveTopology::eTriangleList,
            };

            vk::PipelineViewportStateCreateInfo viewport_state{
                .viewportCount = 1,
                .scissorCount = 1,
            };

            vk::PipelineRasterizationStateCreateInfo rasterizer{
                .depthClampEnable = vk::False,
                .rasterizerDiscardEnable = vk::False,
                .polygonMode = vk::PolygonMode::eFill,
                .cullMode = vk::CullModeFlagBits::eBack,
                .frontFace = vk::FrontFace::eCounterClockwise,
                .lineWidth = 1.0f,
            };

            vk::PipelineMultisampleStateCreateInfo multisampling{
                .rasterizationSamples = vk::SampleCountFlagBits::e1,
                .sampleShadingEnable = vk::False,
            };

            vk::PipelineColorBlendAttachmentState color_blend_attachment{
                .blendEnable = vk::False,
                .colorWriteMask = vk::ColorComponentFlagBits::eR |
                                  vk::ColorComponentFlagBits::eG |
                                  vk::ColorComponentFlagBits::eB |
                                  vk::ColorComponentFlagBits::eA,
            };

            vk::PipelineColorBlendStateCreateInfo color_blending{
                .logicOpEnable = vk::False,
                .logicOp = vk::LogicOp::eCopy,
                .attachmentCount = 1,
                .pAttachments = &color_blend_attachment,
            };

            vk::PipelineDynamicStateCreateInfo dynamic_state{
                .dynamicStateCount = (uint32_t)dynamic_states_.size(),
                .pDynamicStates = dynamic_states_.data(),
            };

            vk::PipelineLayoutCreateInfo pipeline_layout_info{
                .setLayoutCount = 0,
                .pushConstantRangeCount = 0,
            };

            pipeline_layout_ = device.createPipelineLayout(pipeline_layout_info);
            if (!pipeline_layout_)
            {
                std::cerr << "Pipeline layout creation failed\n";
                return false;
            }

            std::cout << "Pipeline layout created\n";

            // graphics pipeline
            vk::Format color_format = vk::Format::eB8G8R8A8Srgb; // TODO: this format should be same as swapchain
            vk::PipelineRenderingCreateInfo rendering_info{
                .colorAttachmentCount = 1,
                .pColorAttachmentFormats = &color_format,
            };

            vk::GraphicsPipelineCreateInfo pipeline_info{
                .pNext = &rendering_info,
                .stageCount = static_cast<uint32_t>(shader_stages_.size()),
                .pStages = shader_stages_.data(),
                .pVertexInputState = &vertex_input_info,
                .pInputAssemblyState = &input_assembly_info,
                .pViewportState = &viewport_state,
                .pRasterizationState = &rasterizer,
                .pMultisampleState = &multisampling,
                .pColorBlendState = &color_blending,
                .pDynamicState = &dynamic_state,
                .layout = pipeline_layout_,
                .renderPass = nullptr,
                .subpass = 0,
            };

            auto result = device.createGraphicsPipeline(nullptr, pipeline_info);
            if (result.result != vk::Result::eSuccess)
            {
                std::cerr << "Failed to create pipeline\n";
                return false;
            }

            std::cout << "Graphics pipeline created\n";
            pipeline_ = result.value;
            return true;
        }

    } // namespace raii

} // namespace kaju