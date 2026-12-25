#include "LDVpipeline.hpp"

#include <fstream>
#include <array>

#include "LDVcontext.hpp"

namespace lets {
    namespace {
        vk::PipelineColorBlendAttachmentState make_blend_state(const BlendMode mode) {
            vk::PipelineColorBlendAttachmentState state{
                .colorWriteMask = vk::ColorComponentFlagBits::eR |
                                  vk::ColorComponentFlagBits::eG |
                                  vk::ColorComponentFlagBits::eB |
                                  vk::ColorComponentFlagBits::eA,
            };

            switch (mode) {
                case BlendMode::None:
                    break;
                case BlendMode::Alpha:
                    state.blendEnable = VK_TRUE;
                    state.srcColorBlendFactor = vk::BlendFactor::eSrcAlpha;
                    state.dstColorBlendFactor = vk::BlendFactor::eOneMinusSrcAlpha;
                    state.colorBlendOp = vk::BlendOp::eAdd;
                    state.srcAlphaBlendFactor = vk::BlendFactor::eOne;
                    state.dstAlphaBlendFactor = vk::BlendFactor::eOneMinusSrcAlpha;
                    state.alphaBlendOp = vk::BlendOp::eAdd;
                    break;
                case BlendMode::Additive:
                    state.blendEnable = VK_TRUE;
                    state.srcColorBlendFactor = vk::BlendFactor::eSrcAlpha;
                    state.dstColorBlendFactor = vk::BlendFactor::eOne;
                    state.colorBlendOp = vk::BlendOp::eAdd;
                    state.srcAlphaBlendFactor = vk::BlendFactor::eOne;
                    state.dstAlphaBlendFactor = vk::BlendFactor::eOne;
                    state.alphaBlendOp = vk::BlendOp::eAdd;
                    break;
            }
            return state;
        }
    }

    void Shader::create(Context *ctx, const std::filesystem::path &path) {
        context_ = ctx;
        // read bytes from file
        std::ifstream file(path, std::ios::ate | std::ios::binary);
        if (!file.is_open()) {
            throw std::runtime_error("Failed to open file: " + path.string());
        }

        std::vector<char> buffer(file.tellg());
        file.seekg(0, std::ios::beg);
        file.read(buffer.data(), static_cast<std::streamsize>(buffer.size()));
        file.close();

        // shader module creation
        const auto device = context_->get_device();
        const vk::ShaderModuleCreateInfo create_info{
            .codeSize = buffer.size() * sizeof(char),
            .pCode = reinterpret_cast<const uint32_t *>(buffer.data()),
        };

        module_ = device.createShaderModule(create_info);
        if (!module_) {
            throw std::runtime_error("Failed to create shader module.");
        }
    }

    void Shader::destroy() const {
        const auto device = context_->get_device();
        device.destroyShaderModule(module_);
    }

    void Pipeline::create(Context *ctx, const PipelineDesc &desc) {
        context_ = ctx;
        const auto device = context_->get_device();

        has_set_layouts_ = !desc.set_layouts.empty();

        // layout
        push_stages_ = desc.push_constant_stages;

        const vk::PushConstantRange push_range{
            .stageFlags = desc.push_constant_stages,
            .offset = 0,
            .size = desc.push_constant_size,
        };

        const vk::PipelineLayoutCreateInfo layout_info{
            .setLayoutCount = static_cast<std::uint32_t>(desc.set_layouts.size()),
            .pSetLayouts = desc.set_layouts.data(),
            .pushConstantRangeCount = desc.push_constant_size > 0 ? 1u : 0u,
            .pPushConstantRanges = &push_range,
        };
        layout_ = device.createPipelineLayout(layout_info);

        // shaders
        const std::array stages{
            vk::PipelineShaderStageCreateInfo{
                .stage = vk::ShaderStageFlagBits::eVertex,
                .module = desc.shader_module,
                .pName = desc.vertex_entry,
            },
            vk::PipelineShaderStageCreateInfo{
                .stage = vk::ShaderStageFlagBits::eFragment,
                .module = desc.shader_module,
                .pName = desc.fragment_entry,
            },
        };

        // fixed function state
        const vk::PipelineVertexInputStateCreateInfo vertex_input{
            .vertexBindingDescriptionCount = static_cast<std::uint32_t>(desc.vertex_bindings.size()),
            .pVertexBindingDescriptions = desc.vertex_bindings.data(),
            .vertexAttributeDescriptionCount = static_cast<std::uint32_t>(desc.vertex_attributes.size()),
            .pVertexAttributeDescriptions = desc.vertex_attributes.data(),
        };

        const vk::PipelineInputAssemblyStateCreateInfo input_assembly{
            .topology = desc.topology,
        };

        constexpr vk::PipelineViewportStateCreateInfo viewport{
            .viewportCount = 1,
            .scissorCount = 1,
        };

        const vk::PipelineRasterizationStateCreateInfo raster{
            .polygonMode = desc.polygon_mode,
            // .cullMode = desc.cull_mode,
            .frontFace = desc.front_face,
            .depthBiasEnable = desc.depth_bias_constant != 0.0f || desc.depth_bias_slope != 0.0f,
            .depthBiasConstantFactor = desc.depth_bias_constant,
            .depthBiasSlopeFactor = desc.depth_bias_slope,
            .lineWidth = desc.line_width,
        };

        vk::PipelineMultisampleStateCreateInfo multisample{
            .rasterizationSamples = desc.samples,
        };

        const vk::PipelineDepthStencilStateCreateInfo depth{
            .depthTestEnable = desc.depth_test,
            .depthWriteEnable = desc.depth_write,
            .depthCompareOp = desc.depth_compare,
        };

        const std::vector blend_states(desc.color_formats.size(), make_blend_state(desc.blend));

        const vk::PipelineColorBlendStateCreateInfo color_blend{
            .attachmentCount = static_cast<std::uint32_t>(blend_states.size()),
            .pAttachments = blend_states.data(),
        };

        constexpr std::array dynamic_states{
            vk::DynamicState::eViewport,
            vk::DynamicState::eScissor,
            vk::DynamicState::eCullMode,
        };
        const vk::PipelineDynamicStateCreateInfo dynamic{
            .dynamicStateCount = static_cast<std::uint32_t>(dynamic_states.size()),
            .pDynamicStates = dynamic_states.data(),
        };

        // dynamic rendering
        const vk::PipelineRenderingCreateInfo rendering{
            .colorAttachmentCount = static_cast<std::uint32_t>(desc.color_formats.size()),
            .pColorAttachmentFormats = desc.color_formats.data(),
            .depthAttachmentFormat = desc.depth_format,
        };

        const vk::GraphicsPipelineCreateInfo info{
            .pNext = &rendering,
            // .stageCount = static_cast<std::uint32_t>(stages.size()),
            .stageCount = desc.fragment_entry ? 2u : 1u,
            .pStages = stages.data(),
            .pVertexInputState = &vertex_input,
            .pInputAssemblyState = &input_assembly,
            .pViewportState = &viewport,
            .pRasterizationState = &raster,
            .pMultisampleState = &multisample,
            .pDepthStencilState = &depth,
            .pColorBlendState = &color_blend,
            .pDynamicState = &dynamic,
            .layout = layout_,
        };

        pipeline_ = device.createGraphicsPipeline(nullptr, info).value;
    }

    void Pipeline::destroy() {
        const auto device = context_->get_device();
        device.waitIdle();

        if (pipeline_) {
            device.destroyPipeline(pipeline_);
            pipeline_ = nullptr;
        }
        if (layout_) {
            device.destroyPipelineLayout(layout_);
            layout_ = nullptr;
        }
    }

    void Pipeline::bind(const vk::CommandBuffer cmd) const {
        cmd.bindPipeline(vk::PipelineBindPoint::eGraphics, pipeline_);
        if (has_set_layouts_) {
            context_->get_descriptor_manager().bind(cmd, layout_); // bind the table
        }
    }
}
