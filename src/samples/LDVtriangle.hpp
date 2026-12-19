#pragma once

#include <GLFW/glfw3.h>

#include "LDVcontext.hpp"
#include "LDVpipeline.hpp"
#include "LDVrenderer.hpp"
#include "LDVwindow.hpp"

namespace lets::samples {
    inline void triangle_sample() {
        Context ctx{};
        ctx.initialize();

        Window window{};
        window.create(&ctx, "Triangle Sample", 800, 600);

        Renderer renderer{};
        renderer.create(&ctx);

        // scene
        RenderTarget back_buffer{};
        RenderTargetDesc back_buffer_desc{.swapchain = true};
        back_buffer.create(&ctx, back_buffer_desc);

        // shader
        Shader shader{};
        shader.create(&ctx, "shaders/triangle.spv");

        // graphics pipeline
        Pipeline pipeline{};
        PipelineDesc pipeline_desc{
            .shader_module = shader.get_module(),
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
                    renderer.cmd().draw(3, 1, 0, 0);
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
        renderer.destroy();
        window.destroy();
        ctx.shutdown();

        glfwTerminate();
    }
}
