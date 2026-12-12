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
#include <imgui.h>
#include <backends/imgui_impl_vulkan.h>
#include <backends/imgui_impl_glfw.h>

#include <print>
#include <chrono>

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
#include "LDVimgui.hpp"

#include "samples/LDVtriangle.hpp"
#include "samples/LDVquad.hpp"
#include "samples/LDVdepth.hpp"

// TODO: create scene loader for sponza
// TODO: create free camera
// TODO: move the transition and image barrier function to config and rename that file to LDV common
// TODO: use descriptor to use UBO and SSBO directly instead of sending address via push constant
// TODO: in dynamic rendering attachment for MSAA use .storeOp = vk::AttachmentStoreOp::eDontCare as we already marked it transient in render target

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
        vk::DeviceAddress object_data;
        std::uint32_t texture;
        std::uint32_t sampler;
    };

    struct TonemapPush {
        std::uint32_t texture;
        std::uint32_t sampler;
        float exposure;
    };
}

constexpr auto msaa_sample_count{vk::SampleCountFlagBits::e4};

int main() {
    // lets::samples::triangle_sample();
    lets::samples::quad_sample();

    return EXIT_SUCCESS;
}

static int main_backup() {
    lets::Context ctx{};
    ctx.initialize();

    lets::Window window{};
    window.create(&ctx, "Renderer", 800, 600);

    lets::Renderer renderer{};
    renderer.create(&ctx);

    // imgui
    lets::ImGuiRenderer imgui{};
    imgui.create(&ctx, &window);

    lets::Shader mesh_shader{};
    mesh_shader.create(&ctx, "shaders/mesh.spv");
    lets::Shader tonemap_shader{};
    tonemap_shader.create(&ctx, "shaders/tonemap.spv");

    // samplers
    lets::Sampler linear_repeat{};
    linear_repeat.create(&ctx, {.max_anisotropy = 16.0f});
    const std::uint32_t sampler_index = ctx.get_descriptor_manager().add_sampler(linear_repeat.handle());

    lets::Sampler linear_clamp{}; // for full screen passes
    linear_clamp.create(&ctx, {.address_mode = vk::SamplerAddressMode::eClampToEdge});
    const std::uint32_t clamp_sampler_index = ctx.get_descriptor_manager().add_sampler(linear_clamp.handle());

    // model
    auto scene = lets::load_gltf_scene("../resources/models/helmet.glb");
    lets::Mesh mesh{};
    mesh.create(&ctx, scene, scene.meshes.at(0));
    std::println("Total mesh count: {}", scene.meshes.size());

    // frame data buffer
    lets::Buffer frame_buffer{};
    lets::BufferDesc frame_buffer_desc{
        .size = sizeof(FrameData),
        .usage = vk::BufferUsageFlagBits::eStorageBuffer,
        .memory = lets::MemoryType::Upload,
        .dynamic = true,
    };
    frame_buffer.create(&ctx, frame_buffer_desc);

    // object data buffer
    lets::Buffer object_buffer{};
    lets::BufferDesc object_buffer_desc{
        .size = sizeof(ObjectData),
        .usage = vk::BufferUsageFlagBits::eStorageBuffer,
        .memory = lets::MemoryType::Upload,
        .dynamic = true,
    };
    object_buffer.create(&ctx, object_buffer_desc);

    // render targets
    lets::RenderTarget scene_target{};
    lets::RenderTargetDesc scene_target_desc{
        .color_formats = {vk::Format::eR16G16B16A16Sfloat}, // HDR format
        .depth_format = vk::Format::eD32Sfloat,
        .samples = msaa_sample_count,
    };
    scene_target.create(&ctx, scene_target_desc);

    lets::RenderTarget back_buffer{};
    lets::RenderTargetDesc back_buffer_desc{.swapchain = true};
    back_buffer.create(&ctx, back_buffer_desc);

    // graphics pipelines
    lets::Pipeline mesh_pipeline{};
    lets::PipelineDesc mesh_pipeline_desc{
        .shader_module = mesh_shader.get_module(),
        .vertex_bindings = lets::Vertex::bindings(),
        .vertex_attributes = lets::Vertex::attributes(),
        .color_formats = {vk::Format::eR16G16B16A16Sfloat}, // HDR format
        .depth_format = scene_target.depth_format(),
        .cull_mode = vk::CullModeFlagBits::eBack,
        .samples = msaa_sample_count,
        .depth_test = true,
        .depth_write = true,
        .set_layouts = {ctx.get_descriptor_manager().layout()},
        .push_constant_size = sizeof(PushConstants),
    };
    mesh_pipeline.create(&ctx, mesh_pipeline_desc);

    lets::Pipeline tonemap_pipeline{};
    lets::PipelineDesc tonemap_pipeline_desc{
        .shader_module = tonemap_shader.get_module(),
        .color_formats = {window.get_swapchain_format()},
        .cull_mode = vk::CullModeFlagBits::eBack,
        .set_layouts = {ctx.get_descriptor_manager().layout()},
        .push_constant_size = sizeof(TonemapPush),
    };
    tonemap_pipeline.create(&ctx, tonemap_pipeline_desc);

    mesh_shader.destroy();
    tonemap_shader.destroy();

    using Clock = std::chrono::steady_clock;
    auto fps_timer = Clock::now();
    std::uint32_t fps_frames = 0;
    float fps = 0.0f;

    while (!glfwWindowShouldClose(window.handle())) {
        glfwPollEvents();

        ++fps_frames;
        const auto now = Clock::now();
        const float elapsed = std::chrono::duration<float>(now - fps_timer).count();

        if (elapsed >= 1.0f) {
            fps = static_cast<float>(fps_frames) / elapsed;
            std::println("FPS: {:.1f}", fps);
            fps_frames = 0;
            fps_timer = now;
        }

        if (renderer.begin_frame(window)) {
            {
                // create frame data
                const auto extent = window.get_extent();
                const float aspect = static_cast<float>(extent.width) / static_cast<float>(extent.height);

                FrameData frame{};
                frame.view = glm::lookAt(glm::vec3(0.0f, 0.0f, 3.0f), glm::vec3(0.0f), glm::vec3(0.0f, 1.0f, 0.0f));
                frame.proj = glm::perspective(glm::radians(60.0f), aspect, 0.1f, 100.0f);
                frame.view_proj = frame.proj * frame.view;
                frame_buffer.set_data(&frame, sizeof(frame), 0, renderer.get_frame_index());

                // object data
                const auto t = static_cast<float>(glfwGetTime());
                glm::mat4 model = glm::rotate(glm::mat4(1.0f), t * 0.5f, glm::vec3(0.0f, 1.0f, 0.0f));
                model = glm::rotate(model, glm::radians(90.0f), glm::vec3(1.0f, 0.0f, 0.0f));

                ObjectData object_data{
                    .model = model,
                };
                object_buffer.set_data(&object_data, sizeof(object_data), 0, renderer.get_frame_index());

                // push constant
                PushConstants pc{
                    .frame_data = frame_buffer.address(renderer.get_frame_index()),
                    .object_data = object_buffer.address(renderer.get_frame_index()),
                    .texture = mesh.get_base_color_index(),
                    .sampler = sampler_index,
                };

                // IMGUI
                ImGui_ImplVulkan_NewFrame();
                ImGui_ImplGlfw_NewFrame();
                ImGui::NewFrame();

                ImGui::Begin("LDV Renderer");
                ImGui::Text("Hello from LDV!");
                ImGui::Separator();
                ImGui::Text("FPS: %.1f", fps);
                ImGui::Separator();
                ImGui::Button("Click Me!");
                ImGui::End();

                ImGui::Render();
                // ~ IMGUI

                renderer.begin_pass(scene_target);
                {
                    mesh_pipeline.bind(renderer.cmd());
                    mesh_pipeline.push(renderer.cmd(), pc);
                    renderer.cmd().bindVertexBuffers(0, mesh.get_vertex_buffer().handle(), vk::DeviceSize{0});
                    renderer.cmd().bindIndexBuffer(mesh.get_index_buffer().handle(), 0, vk::IndexType::eUint32);
                    renderer.cmd().drawIndexed(mesh.get_index_count(), 1, 0, 0, 0);
                }
                renderer.end_pass();

                renderer.begin_pass(back_buffer);
                {
                    tonemap_pipeline.bind(renderer.cmd());
                    TonemapPush tone_push{
                        .texture = scene_target.color_index(0),
                        .sampler = clamp_sampler_index,
                        .exposure = 1.0f,
                    };
                    tonemap_pipeline.push(renderer.cmd(), tone_push);
                    renderer.cmd().draw(3, 1, 0, 0);

                    ImGui_ImplVulkan_RenderDrawData(ImGui::GetDrawData(), renderer.cmd());
                }
                renderer.end_pass();
            }
            renderer.end_frame();
        }
    }

    renderer.wait_idle();

    mesh.destroy();
    object_buffer.destroy();
    frame_buffer.destroy();
    scene_target.destroy();
    back_buffer.destroy();
    tonemap_pipeline.destroy();
    mesh_pipeline.destroy();
    linear_clamp.destroy();
    linear_repeat.destroy();
    imgui.destroy();
    renderer.destroy();
    window.destroy();
    ctx.shutdown();

    glfwTerminate();
    return 0;
}
