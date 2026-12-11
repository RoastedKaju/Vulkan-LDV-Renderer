#include <vulkan/vulkan.hpp>
VULKAN_HPP_DEFAULT_DISPATCH_LOADER_DYNAMIC_STORAGE

#define GLFW_INCLUDE_VULKAN
#include <GLFW/glfw3.h>

#define VMA_IMPLEMENTATION
#include <vk_mem_alloc.hpp>

#define STB_IMAGE_IMPLEMENTATION
#include <stb_image.h>

#define CGLTF_IMPLEMENTATION
#include <cgltf.h>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <print>

#include "LDVconfig.hpp"
#include "LDVcontext.hpp"
#include "LDVwindow.hpp"
#include "LDVrenderer.hpp"
#include "LDVpipeline.hpp"
#include "LDVbuffer.hpp"
#include "LDVimage.hpp"
#include "LDVdescriptor.hpp"
#include "LDVgltf.hpp"
#include "LDVmesh.hpp"

// @TODO: make descriptor a member of context
// @TODO: add multi-sampling
// @TODO: use object data struct instead of pushing model matrix directly in PC

namespace {
    struct FrameData {
        glm::mat4 view;
        glm::mat4 proj;
        glm::mat4 view_proj;
    };

    struct ObjectData {
        glm::mat4 model;
    };

    struct PushConstants {
        vk::DeviceAddress frame_data;
        std::uint32_t texture;
        std::uint32_t sampler;
        glm::mat4 model;
    };
}

int main() {
    lets::Context ctx{};
    ctx.initialize();

    lets::Descriptor descriptors{};
    descriptors.create(&ctx);

    lets::Window window{};
    window.create(&ctx, "Renderer", 800, 600);

    lets::Renderer renderer{};
    renderer.create(&ctx);

    lets::Shader mesh_shader{};
    mesh_shader.create(&ctx, "shaders/mesh.spv");


    // samplers
    lets::Sampler linear_repeat{};
    linear_repeat.create(&ctx, {.max_anisotropy = 16.0f});
    const std::uint32_t sampler_index = descriptors.add_sampler(linear_repeat.handle());

    // model
    auto scene = lets::load_gltf_scene("../models/damaged_helmet.glb");
    lets::Mesh mesh{};
    mesh.create(&ctx, &descriptors, scene, scene.meshes.at(0));

    // frame data buffer
    lets::FrameBuffer frame_buffer{};
    frame_buffer.create(&ctx, sizeof(FrameData));

    // render target
    lets::RenderTarget back_buffer{};
    lets::RenderTargetDesc back_buffer_desc{
        .swapchain = true,
        .depth_format = vk::Format::eD32Sfloat,
    };
    back_buffer.create(&ctx, back_buffer_desc);

    // graphics pipeline
    lets::Pipeline pipeline{};
    lets::PipelineDesc pipeline_desc{
        .shader_module = mesh_shader.get_module(),
        .vertex_bindings = lets::Vertex::bindings(),
        .vertex_attributes = lets::Vertex::attributes(),
        .color_formats = {window.get_swapchain_format()},
        .depth_format = back_buffer.depth_format(),
        .cull_mode = vk::CullModeFlagBits::eBack,
        .depth_test = true,
        .depth_write = true,
        .set_layouts = {descriptors.layout()},
        .push_constant_size = sizeof(PushConstants),
    };
    pipeline.create(&ctx, pipeline_desc);

    mesh_shader.destroy();

    while (!glfwWindowShouldClose(window.get_window())) {
        glfwPollEvents();

        if (renderer.begin_frame(window)) {
            {
                // create frame data
                const auto extent = window.get_extent();
                const float aspect = static_cast<float>(extent.width) / static_cast<float>(extent.height);

                FrameData frame{};
                frame.view = glm::lookAt(glm::vec3(0.0f, 0.0f, 3.0f), glm::vec3(0.0f), glm::vec3(0.0f, 1.0f, 0.0f));
                frame.proj = glm::perspective(glm::radians(60.0f), aspect, 0.1f, 100.0f);
                frame.view_proj = frame.proj * frame.view;
                frame_buffer.write(renderer.get_frame_index(), &frame, sizeof(frame));

                const auto t = static_cast<float>(glfwGetTime());
                glm::mat4 model = glm::rotate(glm::mat4(1.0f), t * 0.5f, glm::vec3(0.0f, 1.0f, 0.0f));
                model = glm::rotate(model, glm::radians(90.0f), glm::vec3(1.0f, 0.0f, 0.0f));

                // push constant
                PushConstants pc{
                    .frame_data = frame_buffer.address(renderer.get_frame_index()),
                    .texture = mesh.get_base_color_index(),
                    .sampler = sampler_index,
                    .model = model,
                };

                renderer.begin_pass(back_buffer);
                {
                    pipeline.bind(renderer.cmd());
                    descriptors.bind(renderer.cmd(), pipeline.get_layout());
                    pipeline.push(renderer.cmd(), pc);
                    renderer.cmd().bindVertexBuffers(0, mesh.get_vertex_buffer().handle(), vk::DeviceSize{0});
                    renderer.cmd().bindIndexBuffer(mesh.get_index_buffer().handle(), 0, vk::IndexType::eUint32);
                    renderer.cmd().drawIndexed(mesh.get_index_count(), 1, 0, 0, 0);
                }
                renderer.end_pass();
            }
            renderer.end_frame();
        }
    }

    renderer.wait_idle();

    mesh.destroy();
    frame_buffer.destroy();
    back_buffer.destroy();
    pipeline.destroy();
    renderer.destroy();
    window.destroy();
    descriptors.destroy();
    ctx.shutdown();

    glfwTerminate();
    return 0;
}
