#include <kaju_pipeline.h>
#include <kaju_device_manager.h>

#include <iostream>
#include <fstream>
#include <string>

namespace kaju
{
    namespace raii
    {
        Pipeline::Pipeline(DeviceManager &device_manager)
        {
            device_manager_ = &device_manager;
        }

        Pipeline::~Pipeline()
        {
            const auto device = device_manager_->get_device();

            destroy_pipeline(device, pipeline_);
            destroy_pipeline_layout(device, pipeline_layout_);
        }

        void Pipeline::add_shader(const ShaderCreationStruct &creation)
        {
            shaders_.push_back(creation);
        }

        bool Pipeline::build_pipeline(const PipelineCreationStruct &creation)
        {
            const auto device = device_manager_->get_device();

            vk::PipelineVertexInputStateCreateInfo vertex_input_info{
                .vertexBindingDescriptionCount = (uint32_t)creation.vertex_bindings.size(),
                .pVertexBindingDescriptions = creation.vertex_bindings.data(),
                .vertexAttributeDescriptionCount = (uint32_t)creation.vertex_attributes.size(),
                .pVertexAttributeDescriptions = creation.vertex_attributes.data(),
            };

            vk::PipelineInputAssemblyStateCreateInfo input_assembly_info{
                .topology = creation.topology,
            };

            vk::PipelineViewportStateCreateInfo viewport_state{
                .viewportCount = 1,
                .scissorCount = 1,
            };

            vk::PipelineRasterizationStateCreateInfo rasterizer{
                .depthClampEnable = vk::False,
                .rasterizerDiscardEnable = vk::False,
                .polygonMode = creation.polygon_mode,
                .cullMode = creation.cull_mode,
                .frontFace = creation.front_face,
                .lineWidth = creation.line_width,
            };

            vk::PipelineMultisampleStateCreateInfo multisampling{
                .rasterizationSamples = creation.samples,
                .sampleShadingEnable = vk::False,
            };

            // for a pipeline that draws straight into swapchain this should match the format of swapchain
            // for a deferred renderer in a single pipeline this will change to more than one format or other stuff like that
            vk::PipelineRenderingCreateInfo rendering_info{
                .colorAttachmentCount = (uint32_t)creation.color_formats.size(),
                .pColorAttachmentFormats = creation.color_formats.data(),
                .depthAttachmentFormat = creation.depth_format,
            };

            // should match the size of color formats else validation will complain
            // pipeline's blend state defines how each fragment is combined with what is already there
            vk::PipelineColorBlendStateCreateInfo color_blending{
                .logicOpEnable = vk::False,
                .logicOp = vk::LogicOp::eCopy,
                .attachmentCount = (uint32_t)creation.blend.size(),
                .pAttachments = creation.blend.data(),
            };

            vk::PipelineDynamicStateCreateInfo dynamic_state{
                .dynamicStateCount = (uint32_t)creation.dynamic_states.size(),
                .pDynamicStates = creation.dynamic_states.data(),
            };

            vk::PipelineDepthStencilStateCreateInfo depth_state{
                .depthTestEnable = creation.depth_test,
                .depthWriteEnable = creation.depth_write,
                .depthCompareOp = creation.depth_compare,
            };

            vk::PipelineLayoutCreateInfo pipeline_layout_info{
                .setLayoutCount = (uint32_t)creation.set_layouts.size(),
                .pSetLayouts = creation.set_layouts.data(),
                .pushConstantRangeCount = (uint32_t)creation.push_constants.size(),
                .pPushConstantRanges = creation.push_constants.data(),
            };

            pipeline_layout_ = device.createPipelineLayout(pipeline_layout_info);
            if (!pipeline_layout_)
            {
                std::cerr << "Pipeline layout creation failed\n";
                return false;
            }

            std::cout << "Pipeline layout created\n";

            // create shader create info from shader creation structs
            std::vector<vk::PipelineShaderStageCreateInfo> stages;
            stages.reserve(shaders_.size());
            for (const auto &shader : shaders_)
            {
                const vk::PipelineShaderStageCreateInfo create_info{
                    .stage = shader.stage,
                    .module = shader.module,
                    .pName = shader.entry.c_str(),
                };
                stages.push_back(create_info);
            }

            vk::GraphicsPipelineCreateInfo pipeline_info{
                .pNext = &rendering_info,
                .stageCount = static_cast<uint32_t>(stages.size()),
                .pStages = stages.data(),
                .pVertexInputState = &vertex_input_info,
                .pInputAssemblyState = &input_assembly_info,
                .pViewportState = &viewport_state,
                .pRasterizationState = &rasterizer,
                .pMultisampleState = &multisampling,
                .pDepthStencilState = &depth_state,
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

        void Pipeline::destroy_pipeline(vk::Device device, vk::Pipeline pipeline)
        {
            if (pipeline)
            {
                device.destroyPipeline(pipeline);
                std::cout << "Pipeline destroyed\n";
            }
        }

        void Pipeline::destroy_pipeline_layout(vk::Device device, vk::PipelineLayout layout)
        {
            if (layout)
            {
                device.destroyPipelineLayout(layout);
                std::cout << "Pipeline layout destroyed\n";
            }
        }

    } // namespace raii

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

    vk::PipelineColorBlendAttachmentState create_pipeline_blend_opaque()
    {
        return {
            .blendEnable = vk::False,
            .colorWriteMask = vk::ColorComponentFlagBits::eR |
                              vk::ColorComponentFlagBits::eG |
                              vk::ColorComponentFlagBits::eB |
                              vk::ColorComponentFlagBits::eA,
        };
    }

    vk::PipelineColorBlendAttachmentState create_pipeline_blend_alpha()
    {
        return {
            .blendEnable = vk::True,
            .srcColorBlendFactor = vk::BlendFactor::eSrcAlpha,
            .dstColorBlendFactor = vk::BlendFactor::eOneMinusSrcAlpha,
            .colorBlendOp = vk::BlendOp::eAdd,
            .srcAlphaBlendFactor = vk::BlendFactor::eOne,
            .dstAlphaBlendFactor = vk::BlendFactor::eOneMinusSrcAlpha,
            .alphaBlendOp = vk::BlendOp::eAdd,
            .colorWriteMask = vk::ColorComponentFlagBits::eR |
                              vk::ColorComponentFlagBits::eG |
                              vk::ColorComponentFlagBits::eB |
                              vk::ColorComponentFlagBits::eA,
        };
    }

} // namespace kaju