#pragma once

#include <GLFW/glfw3.h>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <vector>

#include "LDVcontext.hpp"
#include "LDVpipeline.hpp"
#include "LDVrenderer.hpp"
#include "LDVwindow.hpp"
#include "LDVbuffer.hpp"
#include "LDVgltf.hpp"
#include "LDVmesh.hpp"
#include "LDVcamera.hpp"
#include "LDVimage.hpp"
#include "LDVskybox.hpp"

namespace lets::samples {
    struct SponzaSampleVertex {
        glm::vec3 pos;
        glm::vec3 normal;
        glm::vec3 color;
        glm::vec2 texCoord;

        static std::vector<vk::VertexInputBindingDescription> bindings() {
            return {{.binding = 0, .stride = sizeof(SponzaSampleVertex), .inputRate = vk::VertexInputRate::eVertex}};
        }

        static std::vector<vk::VertexInputAttributeDescription> attributes() {
            return {
                {.location = 0, .binding = 0, .format = vk::Format::eR32G32B32Sfloat, .offset = offsetof(SponzaSampleVertex, pos)},
                {.location = 1, .binding = 0, .format = vk::Format::eR32G32B32Sfloat, .offset = offsetof(SponzaSampleVertex, normal)},
                {.location = 2, .binding = 0, .format = vk::Format::eR32G32B32Sfloat, .offset = offsetof(SponzaSampleVertex, color)},
                {.location = 3, .binding = 0, .format = vk::Format::eR32G32Sfloat, .offset = offsetof(SponzaSampleVertex, texCoord)},
            };
        }
    };

    struct SponzaSampleFrameData {
        glm::mat4 view;
        glm::mat4 proj;
        glm::mat4 view_proj;
    };

    struct SponzaSampleObjectData {
        glm::mat4 model;
    };

    struct SponzaSamplePushConstants {
        vk::DeviceAddress frame_data;
        vk::DeviceAddress object_data;
        std::uint32_t texture;
        std::uint32_t sampler;
    };

    struct SponzaSampleSkyboxPushConstants {
        glm::mat4 inv_view_proj;
        std::uint32_t texture;
        std::uint32_t sampler;
    };

    struct SponzaSampleSkycubePushConstants {
        glm::mat4 view_proj;
        std::uint32_t texture;
        std::uint32_t sampler;
    };

    struct SponzaSampleTonemapPushConstants {
        std::uint32_t texture;
        std::uint32_t sampler;
        float exposure;
    };

    constexpr auto sponza_msaa_sample_count{vk::SampleCountFlagBits::e4};

    inline void sponza_sample() {
        Context ctx{};
        ctx.initialize();

        Window window{};
        window.create(&ctx, "Sponza Sample", 800, 600);

        Renderer renderer{};
        renderer.create(&ctx);

        // camera
        Camera camera{};
        CameraDesc camera_desc{
            .movement_speed = 20.0f,
            .sprint_multiplier = 5.5f,
            .fov = 90.0f,
            .near_plane = 1.0f,
            .far_plane = 1000.0f,
        };
        camera.create(&window, camera_desc);
        camera.set_position(glm::vec3(0.0f, 3.5f, 0.0f));
        camera.look_at(glm::vec3(1.0f, 3.5f, 0.0f));

        // samplers
        Sampler linear_repeat{};
        linear_repeat.create(&ctx, {.max_anisotropy = 16.0f});
        const std::uint32_t sampler_index = ctx.get_descriptor_manager().add_sampler(linear_repeat.handle());

        Sampler linear_clamp{}; // for full screen passes
        linear_clamp.create(&ctx, {.address_mode = vk::SamplerAddressMode::eClampToEdge});
        const std::uint32_t clamp_sampler_index = ctx.get_descriptor_manager().add_sampler(linear_clamp.handle());

        // shaders
        Shader mesh_shader{};
        mesh_shader.create(&ctx, "shaders/sponza.spv");

        Shader tonemap_shader{};
        tonemap_shader.create(&ctx, "shaders/tonemap.spv");

        // Shader skybox_shader{};
        // skybox_shader.create(&ctx, "shaders/skybox.spv");

        Shader skycube_shader{};
        skycube_shader.create(&ctx, "shaders/skycube.spv");

        // model
        auto scene = load_gltf_scene("../resources/models/sponza.glb");
        std::vector<Mesh> meshes(scene.meshes.size());
        for (std::size_t i = 0; i < meshes.size(); ++i) {
            meshes.at(i).create(&ctx, scene, scene.meshes.at(i));
        }

        // load cubemap
        Skybox skybox{};
        skybox.create(&ctx, "../resources/images/sky.hdr");

        // frame data buffer
        Buffer frame_buffer{};
        BufferDesc frame_buffer_desc{
            .size = sizeof(SponzaSampleFrameData),
            .usage = vk::BufferUsageFlagBits::eStorageBuffer,
            .memory = MemoryType::Upload,
            .dynamic = true,
        };
        frame_buffer.create(&ctx, frame_buffer_desc);

        // object data buffer
        Buffer object_buffer{};
        BufferDesc object_buffer_desc{
            .size = sizeof(SponzaSampleObjectData),
            .usage = vk::BufferUsageFlagBits::eStorageBuffer,
            .memory = MemoryType::Upload,
            .dynamic = true,
        };
        object_buffer.create(&ctx, object_buffer_desc);

        // render targets
        RenderTarget scene_target{};
        RenderTargetDesc scene_target_desc{
            .color_formats = {vk::Format::eR16G16B16A16Sfloat}, // HDR format
            .depth_format = vk::Format::eD32Sfloat,
            .samples = sponza_msaa_sample_count,
        };
        scene_target.create(&ctx, scene_target_desc);

        RenderTarget back_buffer{};
        RenderTargetDesc back_buffer_desc{.swapchain = true};
        back_buffer.create(&ctx, back_buffer_desc);

        // graphics pipeline
        Pipeline mesh_pipeline{};
        PipelineDesc mesh_pipeline_desc{
            .shader_module = mesh_shader.get_module(),
            .vertex_bindings = SponzaSampleVertex::bindings(),
            .vertex_attributes = SponzaSampleVertex::attributes(),
            .color_formats = {vk::Format::eR16G16B16A16Sfloat}, // HDR format
            .depth_format = scene_target.depth_format(),
            .cull_mode = vk::CullModeFlagBits::eBack,
            .samples = sponza_msaa_sample_count,
            .depth_test = true,
            .depth_write = true,
            .set_layouts = {ctx.get_descriptor_manager().layout()},
            .push_constant_size = sizeof(SponzaSamplePushConstants),
        };
        mesh_pipeline.create(&ctx, mesh_pipeline_desc);

        // Pipeline skybox_pipeline{};
        // PipelineDesc skybox_pipeline_desc{
        //     .shader_module = skybox_shader.get_module(),
        //     .color_formats = {vk::Format::eR16G16B16A16Sfloat},
        //     .depth_format = scene_target.depth_format(),
        //     .cull_mode = vk::CullModeFlagBits::eNone,
        //     .samples = sponza_msaa_sample_count,
        //     .depth_test = true,
        //     .depth_write = false,
        //     .set_layouts = {ctx.get_descriptor_manager().layout()},
        //     .push_constant_size = sizeof(SponzaSampleSkyboxPushConstants),
        // };
        // skybox_pipeline.create(&ctx, skybox_pipeline_desc);


        Pipeline skycube_pipeline{};
        PipelineDesc skycube_pipeline_desc{
            .shader_module = skycube_shader.get_module(),
            .color_formats = {vk::Format::eR16G16B16A16Sfloat},
            .depth_format = scene_target.depth_format(),
            .cull_mode = vk::CullModeFlagBits::eNone,
            .samples = sponza_msaa_sample_count,
            .depth_test = true,
            .depth_write = false,
            .set_layouts = {ctx.get_descriptor_manager().layout()},
            .push_constant_size = sizeof(SponzaSampleSkycubePushConstants),
        };
        skycube_pipeline.create(&ctx, skycube_pipeline_desc);

        Pipeline tonemap_pipeline{};
        PipelineDesc tonemap_pipeline_desc{
            .shader_module = tonemap_shader.get_module(),
            .color_formats = {window.get_swapchain_format()},
            .cull_mode = vk::CullModeFlagBits::eBack,
            .set_layouts = {ctx.get_descriptor_manager().layout()},
            .push_constant_size = sizeof(SponzaSampleTonemapPushConstants),
        };
        tonemap_pipeline.create(&ctx, tonemap_pipeline_desc);

        double last_time = glfwGetTime();
        bool tab_was_pressed = false;

        while (!glfwWindowShouldClose(window.handle())) {
            glfwPollEvents();

            const double now = glfwGetTime();
            const auto delta_time = static_cast<float>(now - last_time);
            last_time = now;

            const bool tab_pressed = glfwGetKey(window.handle(), GLFW_KEY_TAB) == GLFW_PRESS;
            if (tab_pressed && !tab_was_pressed) {
                camera.capture_mouse(!camera.is_mouse_captured());
            }
            tab_was_pressed = tab_pressed;

            camera.update(delta_time);

            if (renderer.begin_frame(window)) {
                // create frame data
                const auto extent = window.get_extent();
                const float aspect = extent.height > 0 ? static_cast<float>(extent.width) / static_cast<float>(extent.height) : 1.0f;

                SponzaSampleFrameData frame{};
                frame.view = camera.view_matrix();
                frame.proj = camera.proj_matrix(aspect);
                frame.view_proj = frame.proj * frame.view;
                frame_buffer.set_data(&frame, sizeof(frame), 0, renderer.get_frame_index());

                // object data
                auto model = glm::mat4(1.0f);
                model = glm::scale(model, glm::vec3(0.3f));
                SponzaSampleObjectData object_data{.model = model};
                object_buffer.set_data(&object_data, sizeof(object_data), 0, renderer.get_frame_index());

                // draw scene
                renderer.begin_pass(scene_target);
                {
                    // draw sponza
                    mesh_pipeline.bind(renderer.cmd());

                    for (const auto &mesh: meshes) {
                        SponzaSamplePushConstants pc{
                            .frame_data = frame_buffer.address(renderer.get_frame_index()),
                            .object_data = object_buffer.address(renderer.get_frame_index()),
                            .texture = mesh.get_base_color_index(),
                            .sampler = sampler_index,
                        };
                        mesh_pipeline.push(renderer.cmd(), pc);
                        renderer.cmd().bindVertexBuffers(0, mesh.get_vertex_buffer().handle(), vk::DeviceSize{0});
                        renderer.cmd().bindIndexBuffer(mesh.get_index_buffer().handle(), 0, vk::IndexType::eUint32);
                        renderer.cmd().drawIndexed(mesh.get_index_count(), 1, 0, 0, 0);
                    }

                    // draw skybox
                    // skybox_pipeline.bind(renderer.cmd());
                    // SponzaSampleSkyboxPushConstants sky_pc{
                    //     .inv_view_proj = glm::inverse(frame.proj * glm::mat4(glm::mat3(frame.view))),
                    //     .texture = skybox.get_texture_index(),
                    //     .sampler = clamp_sampler_index,
                    // };
                    // skybox_pipeline.push(renderer.cmd(), sky_pc);
                    // renderer.cmd().draw(3, 1, 0, 0);

                    // draw skybox
                    skycube_pipeline.bind(renderer.cmd());
                    SponzaSampleSkycubePushConstants sky_pc{
                        .view_proj = frame.proj * glm::mat4(glm::mat3(frame.view)),
                        .texture = skybox.get_texture_index(),
                        .sampler = clamp_sampler_index,
                    };
                    skycube_pipeline.push(renderer.cmd(), sky_pc);
                    renderer.cmd().draw(36, 1, 0, 0);
                }
                renderer.end_pass();

                // fullscreen swapchain pass
                renderer.begin_pass(back_buffer);
                {
                    tonemap_pipeline.bind(renderer.cmd());
                    SponzaSampleTonemapPushConstants tone_push{
                        .texture = scene_target.color_index(0),
                        .sampler = clamp_sampler_index,
                        .exposure = 1.0f,
                    };
                    tonemap_pipeline.push(renderer.cmd(), tone_push);
                    renderer.cmd().draw(3, 1, 0, 0);
                }
                renderer.end_pass();

                renderer.end_frame();
            }
        }

        // clean-up
        renderer.wait_idle();

        tonemap_pipeline.destroy();
        // skybox_pipeline.destroy();
        skycube_pipeline.destroy();
        mesh_pipeline.destroy();
        back_buffer.destroy();
        scene_target.destroy();
        object_buffer.destroy();
        frame_buffer.destroy();
        for (auto &mesh: meshes) {
            mesh.destroy();
        }
        tonemap_shader.destroy();
        // skybox_shader.destroy();
        skycube_shader.destroy();
        mesh_shader.destroy();
        linear_clamp.destroy();
        linear_repeat.destroy();
        skybox.destroy();
        renderer.destroy();
        window.destroy();
        ctx.shutdown();

        glfwTerminate();
    }
}
