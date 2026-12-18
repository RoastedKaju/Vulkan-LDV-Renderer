// #pragma once
//
// #include <GLFW/glfw3.h>
// #include <glm/glm.hpp>
// #include <glm/gtc/matrix_transform.hpp>
//
// #include "LDVcontext.hpp"
// #include "LDVpipeline.hpp"
// #include "LDVrenderer.hpp"
// #include "LDVwindow.hpp"
// #include "LDVbuffer.hpp"
// #include "LDVgltf.hpp"
// #include "LDVmesh.hpp"
//
// namespace lets::samples {
//     struct DepthSampleVertex {
//         glm::vec3 pos;
//         glm::vec3 normal;
//         glm::vec3 color;
//         glm::vec2 texCoord;
//
//         static std::vector<vk::VertexInputBindingDescription> bindings() {
//             return {{.binding = 0, .stride = sizeof(Vertex), .inputRate = vk::VertexInputRate::eVertex}};
//         }
//
//         static std::vector<vk::VertexInputAttributeDescription> attributes() {
//             return {
//                 {.location = 0, .binding = 0, .format = vk::Format::eR32G32B32Sfloat, .offset = offsetof(Vertex, pos)},
//                 {.location = 1, .binding = 0, .format = vk::Format::eR32G32B32Sfloat, .offset = offsetof(Vertex, normal)},
//                 {.location = 2, .binding = 0, .format = vk::Format::eR32G32B32Sfloat, .offset = offsetof(Vertex, color)},
//                 {.location = 3, .binding = 0, .format = vk::Format::eR32G32Sfloat, .offset = offsetof(Vertex, texCoord)},
//             };
//         }
//     };
//
//     struct DepthSampleFrameData {
//         glm::mat4 view;
//         glm::mat4 proj;
//         glm::mat4 view_proj;
//     };
//
//     struct DepthSampleObjectData {
//         glm::mat4 model;
//     };
//
//     struct DepthSamplePushConstants {
//         vk::DeviceAddress frame_data;
//         vk::DeviceAddress object_data;
//         std::uint32_t texture;
//         std::uint32_t sampler;
//     };
//
//     inline void depth_sample() {
//         Context ctx{};
//         ctx.initialize();
//
//         Window window{};
//         window.create(&ctx, "Depth Sample", 800, 600);
//
//         Renderer renderer{};
//         renderer.create(&ctx);
//
//         // sampler
//         Sampler linear_repeat{};
//         linear_repeat.create(&ctx, {.max_anisotropy = 16.0f});
//         const std::uint32_t sampler_index = ctx.get_descriptor_manager().add_sampler(linear_repeat.handle());
//
//         // load avocado mesh
//         auto scene = load_gltf_scene("../resources/models/avocado.glb");
//         Mesh avocado_mesh{};
//         avocado_mesh.create(&ctx, scene, scene.meshes.at(0));
//
//         // frame data buffer
//         Buffer frame_buffer{};
//         BufferDesc frame_buffer_desc{
//             .size = sizeof(DepthSampleFrameData),
//             .usage = vk::BufferUsageFlagBits::eStorageBuffer,
//             .memory = MemoryType::Upload,
//             .dynamic = true,
//         };
//         frame_buffer.create(&ctx, frame_buffer_desc);
//
//         // object data buffer
//         Buffer object_buffer{};
//         BufferDesc object_buffer_desc{
//             .size = sizeof(DepthSampleObjectData),
//             .usage = vk::BufferUsageFlagBits::eStorageBuffer,
//             .memory = lets::MemoryType::Upload,
//             .dynamic = true,
//         };
//         object_buffer.create(&ctx, object_buffer_desc);
//
//         // back buffer
//         RenderTarget back_buffer{};
//         RenderTargetDesc back_buffer_desc{
//             .swapchain = true,
//             .depth_format = vk::Format::eD32Sfloat,
//         };
//         back_buffer.create(&ctx, back_buffer_desc);
//
//         // shader
//         Shader shader{};
//         shader.create(&ctx, "shaders/mesh.spv");
//
//         // graphics pipeline
//         Pipeline pipeline{};
//         PipelineDesc pipeline_desc{
//             .shader_module = shader.get_module(),
//             .vertex_bindings = DepthSampleVertex::bindings(),
//             .vertex_attributes = DepthSampleVertex::attributes(),
//             .color_formats = {window.get_swapchain_format()},
//             .depth_format = back_buffer.depth_format(),
//             .cull_mode = vk::CullModeFlagBits::eBack,
//             .depth_test = true,
//             .depth_write = true,
//             .set_layouts = {ctx.get_descriptor_manager().layout()},
//             .push_constant_size = sizeof(DepthSamplePushConstants),
//         };
//         pipeline.create(&ctx, pipeline_desc);
//
//         while (!glfwWindowShouldClose(window.handle())) {
//             glfwPollEvents();
//
//             if (renderer.begin_frame(window)) {
//                 // frame data
//                 const auto extent = window.get_extent();
//                 const float aspect = static_cast<float>(extent.width) / static_cast<float>(extent.height);
//
//                 DepthSampleFrameData frame{};
//                 frame.view = glm::lookAt(glm::vec3(0.0f, 0.0f, 3.0f), glm::vec3(0.0f), glm::vec3(0.0f, 1.0f, 0.0f));
//                 frame.proj = glm::perspectiveRH_ZO(glm::radians(60.0f), aspect, 100.0f, 0.1f);
//                 frame.view_proj = frame.proj * frame.view;
//                 frame_buffer.set_data(&frame, sizeof(frame), 0, renderer.get_frame_index());
//
//                 // object data
//                 const auto t = static_cast<float>(glfwGetTime());
//                 glm::mat4 model = glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, -0.5f, 0.0f));
//                 model = glm::rotate(model, t * 0.5f, glm::vec3(0.0f, 1.0f, 0.0f));
//                 model = glm::rotate(model, glm::radians(90.0f), glm::vec3(1.0f, 0.0f, 0.0f));
//
//                 DepthSampleObjectData object_data{.model = model};
//                 object_buffer.set_data(&object_data, sizeof(object_data), 0, renderer.get_frame_index());
//
//                 // push constant
//                 DepthSamplePushConstants push_constants{
//                     .frame_data = frame_buffer.address(renderer.get_frame_index()),
//                     .object_data = object_buffer.address(renderer.get_frame_index()),
//                     .texture = avocado_mesh.get_base_color_index(),
//                     .sampler = sampler_index,
//                 };
//
//                 renderer.begin_pass(back_buffer);
//                 {
//                     pipeline.bind(renderer.cmd());
//                     pipeline.push(renderer.cmd(), push_constants);
//                     renderer.cmd().bindVertexBuffers(0, avocado_mesh.get_vertex_buffer().handle(), vk::DeviceSize{0});
//                     renderer.cmd().bindIndexBuffer(avocado_mesh.get_index_buffer().handle(), 0, vk::IndexType::eUint32);
//                     renderer.cmd().drawIndexed(avocado_mesh.get_index_count(), 1, 0, 0, 0);
//                 }
//                 renderer.end_pass();
//
//                 renderer.end_frame();
//             }
//         }
//
//         renderer.wait_idle();
//
//         pipeline.destroy();
//         shader.destroy();
//         back_buffer.destroy();
//         object_buffer.destroy();
//         frame_buffer.destroy();
//         avocado_mesh.destroy();
//         linear_repeat.destroy();
//         renderer.destroy();
//         window.destroy();
//         ctx.shutdown();
//
//         glfwTerminate();
//     }
// }
