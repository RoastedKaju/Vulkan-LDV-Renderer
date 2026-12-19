#pragma once

#include <GLFW/glfw3.h>
#include <glm/glm.hpp>

#include "LDVcontext.hpp"
#include "LDVpipeline.hpp"
#include "LDVrenderer.hpp"
#include "LDVwindow.hpp"
#include "LDVbuffer.hpp"

namespace lets::samples {
    struct QuadVertex {
        glm::vec3 position;
        glm::vec3 color;

        static std::vector<vk::VertexInputBindingDescription> bindings() {
            return {{.binding = 0, .stride = sizeof(QuadVertex), .inputRate = vk::VertexInputRate::eVertex}};
        }

        static std::vector<vk::VertexInputAttributeDescription> attributes() {
            return {
                {.location = 0, .binding = 0, .format = vk::Format::eR32G32B32Sfloat, .offset = offsetof(QuadVertex, position)},
                {.location = 1, .binding = 0, .format = vk::Format::eR32G32B32Sfloat, .offset = offsetof(QuadVertex, color)},
            };
        }
    };

    const std::vector<QuadVertex> quad_vertices = {
        {.position = {-0.5f, -0.5f, 0.0f}, .color = {1.0f, 0.0f, 0.0f}},
        {.position = {0.5f, -0.5f, 0.0f}, .color = {0.0f, 1.0f, 0.0f}},
        {.position = {0.5f, 0.5f, 0.0f}, .color = {0.0f, 0.0f, 1.0f}},
        {.position = {-0.5f, 0.5f, 0.0f}, .color = {1.0f, 1.0f, 0.0f}},
    };

    const std::vector<uint16_t> quad_indices = {0, 1, 2, 2, 3, 0};

    inline void quad_sample() {
        Context ctx{};
        ctx.initialize();

        Window window{};
        window.create(&ctx, "Quad Sample", 800, 600);

        Renderer renderer{};
        renderer.create(&ctx);

        // buffers
        Buffer vertex_buffer{};
        BufferDesc vertex_buffer_desc{
            .size = quad_vertices.size() * sizeof(QuadVertex),
            .usage = vk::BufferUsageFlagBits::eVertexBuffer,
            .memory = MemoryType::Device,
        };
        vertex_buffer.create(&ctx, vertex_buffer_desc);
        vertex_buffer.set_data(quad_vertices.data(), vertex_buffer_desc.size);

        Buffer index_buffer{};
        BufferDesc index_buffer_desc{
            .size = quad_indices.size() * sizeof(uint16_t),
            .usage = vk::BufferUsageFlagBits::eIndexBuffer,
            .memory = MemoryType::Device,
        };
        index_buffer.create(&ctx, index_buffer_desc);
        index_buffer.set_data(quad_indices.data(), index_buffer_desc.size);

        // scene
        RenderTarget back_buffer{};
        RenderTargetDesc back_buffer_desc{.swapchain = true};
        back_buffer.create(&ctx, back_buffer_desc);

        // shader
        Shader shader{};
        shader.create(&ctx, "shaders/quad.spv");

        // graphics pipeline
        Pipeline pipeline{};
        PipelineDesc pipeline_desc{
            .shader_module = shader.get_module(),
            .vertex_bindings = QuadVertex::bindings(),
            .vertex_attributes = QuadVertex::attributes(),
            .color_formats = {window.get_swapchain_format()},
        };
        pipeline.create(&ctx, pipeline_desc);

        while (!glfwWindowShouldClose(window.handle())) {
            glfwPollEvents();

            if (renderer.begin_frame(window)) {
                // pass
                renderer.begin_pass(back_buffer);
                {
                    pipeline.bind(renderer.cmd());
                    renderer.cmd().setCullMode(vk::CullModeFlagBits::eNone);
                    renderer.cmd().bindVertexBuffers(0, vertex_buffer.handle(), vk::DeviceSize{0});
                    renderer.cmd().bindIndexBuffer(index_buffer.handle(), 0, vk::IndexType::eUint16);
                    renderer.cmd().drawIndexed(6, 1, 0, 0, 0);
                }
                renderer.end_pass();

                renderer.end_frame();
            }
        }
        // clean-up
        renderer.wait_idle();

        pipeline.destroy();
        shader.destroy();
        back_buffer.destroy();
        index_buffer.destroy();
        vertex_buffer.destroy();
        renderer.destroy();
        window.destroy();
        ctx.shutdown();

        glfwTerminate();
    }
}
