#include <iostream>
#include <vector>
#include <memory>

#define GLFW_INCLUDE_VULKAN
#include <GLFW/glfw3.h>
#include <glm/glm.hpp>

#include <kaju_config.h>
#include <kaju_device_manager.h>
#include <kaju_surface.h>
#include <kaju_pipeline.h>
#include <kaju_renderer.h>
#include <kaju_buffer.h>
#include <kaju_image.h>
#include <kaju_gltf_loader.hpp>

// TODO: add swapchain creation struct to surface
// TODO: maybe introduce a window class to get things like framebuffer size, is minimized and other swapchain reposibilities
// TODO: make some helpers for one time command submits as seen in buffer class and image
// TODO: move constructors for surface
// TODO: move constructors for image
// TODO: convert uniform buffer back to non-template
// TODO: remake descriptor manager so sets are also decoupled from uniform buffer
// TODO: check vulkan tutorial for alignment for GLM

constexpr uint32_t WIDTH = 800;
constexpr uint32_t HEIGHT = 600;

static void framebuffer_resized(GLFWwindow *window, int width, int height)
{
    auto *surface = static_cast<kaju::raii::Surface *>(glfwGetWindowUserPointer(window));
    surface->get_swapchain()->on_framebuffer_resized(width, height);
}

// quad vertices (two quads: z = 0.0f and z = -0.5f)
constexpr std::array<kaju::Vertex, 8> quad_verts = {
    // First quad (z = 0.0f, normal facing +Z)
    kaju::Vertex{glm::vec3{-0.5f, 0.5f, 0.0f}, glm::vec3{0.0f, 0.0f, 1.0f}, glm::vec2{0.0f, 0.0f}},  // 0: top-left
    kaju::Vertex{glm::vec3{-0.5f, -0.5f, 0.0f}, glm::vec3{0.0f, 0.0f, 1.0f}, glm::vec2{0.0f, 1.0f}}, // 1: bottom-left
    kaju::Vertex{glm::vec3{0.5f, -0.5f, 0.0f}, glm::vec3{0.0f, 0.0f, 1.0f}, glm::vec2{1.0f, 1.0f}},  // 2: bottom-right
    kaju::Vertex{glm::vec3{0.5f, 0.5f, 0.0f}, glm::vec3{0.0f, 0.0f, 1.0f}, glm::vec2{1.0f, 0.0f}},   // 3: top-right

    // Second quad (z = -0.5f, normal facing +Z)
    kaju::Vertex{glm::vec3{-0.5f, 0.0f, -0.5f}, glm::vec3{0.0f, 0.0f, 1.0f}, glm::vec2{0.0f, 0.0f}},  // 4: top-left
    kaju::Vertex{glm::vec3{-0.5f, -1.0f, -0.5f}, glm::vec3{0.0f, 0.0f, 1.0f}, glm::vec2{0.0f, 1.0f}}, // 5: bottom-left
    kaju::Vertex{glm::vec3{0.5f, -1.0f, -0.5f}, glm::vec3{0.0f, 0.0f, 1.0f}, glm::vec2{1.0f, 1.0f}},  // 6: bottom-right
    kaju::Vertex{glm::vec3{0.5f, 0.0f, -0.5f}, glm::vec3{0.0f, 0.0f, 1.0f}, glm::vec2{1.0f, 0.0f}},   // 7: top-right
};

// indices (12 indices = 2 quads * 6 indices)
constexpr std::array<uint16_t, 12> quad_indices = {
    0,
    1,
    2,
    2,
    3,
    0,
    4,
    5,
    6,
    6,
    7,
    4,
};

int main()
{
    GLFWwindow *window = nullptr;

    if (!glfwInit())
    {
        return EXIT_FAILURE;
    }

    glfwWindowHint(GLFW_CLIENT_API, GLFW_NO_API);
    glfwWindowHint(GLFW_RESIZABLE, GLFW_TRUE);

    window = glfwCreateWindow(WIDTH, HEIGHT, "GLFW Window", nullptr, nullptr);
    if (!window)
    {
        glfwTerminate();
        return EXIT_FAILURE;
    }

    // Kaju
    kaju::DeviceManagerCreationStruct device_manager_creation{};

    kaju::raii::DeviceManager device_manager{device_manager_creation};
    kaju::raii::SurfaceManager surface_manager{device_manager};
    kaju::raii::Renderer renderer{device_manager};

    // sampler
    kaju::raii::Sampler linear_sampler{device_manager, {.max_anisotropy = 16.0f}};

    // add glfw surface to kaju
    VkSurfaceKHR surface;
    glfwCreateWindowSurface(device_manager.get_instance(), window, nullptr, &surface);

    int width, height;
    glfwGetFramebufferSize(window, &width, &height);
    surface_manager.add_surface(surface, width, height);

    glfwSetWindowUserPointer(window, surface_manager.get_surface(0));
    glfwSetFramebufferSizeCallback(window, &framebuffer_resized);

    // compile shaders
    const auto code = kaju::read_bytes_from_file("shaders/mesh.spv");
    const auto module = kaju::create_shader_module(device_manager.get_device(), code);

    // frame uniform buffer
    kaju::raii::PerFrameBuffer<kaju::UBOModelViewProjection> mvp_ubo{device_manager, 0};

    // load model
    auto scene = kaju::load_gltf("../../models/damaged_helmet.glb");
    std::cout << scene.meshes.size() << std::endl;
    const auto &mesh = scene.meshes[0];
    const auto &material = scene.materials.at(mesh.material_index);
    const auto &helmet_data = scene.images.at(material.base_color_image);
    const size_t vertex_bytes = mesh.vertices.size() * sizeof(kaju::Vertex);
    const size_t index_bytes = mesh.indices.size() * sizeof(uint32_t);
    // bindless image for base color
    kaju::ImageCreationStruct helmet_image_creation{
        .extent = {helmet_data.width, helmet_data.height},
        .format = vk::Format::eR8G8B8A8Srgb,
        .usage = vk::ImageUsageFlagBits::eSampled | vk::ImageUsageFlagBits::eTransferDst | vk::ImageUsageFlagBits::eTransferSrc,
        .aspect = vk::ImageAspectFlagBits::eColor,
        .mip_levels = helmet_data.mip_levels,
        .samples = vk::SampleCountFlagBits::e1,
    };
    kaju::raii::Image helmet_image{device_manager, helmet_image_creation};
    helmet_image.write(helmet_data);
    device_manager.get_descriptor_manager()->write_image_set(device_manager.get_descriptor_manager()->get_bindless_set(), 0,
                                                             helmet_image.get_view(), linear_sampler.get_sampler(),
                                                             vk::ImageLayout::eShaderReadOnlyOptimal, 0);

    // vertex buffer
    kaju::BufferCreationStruct vertex_buffer_creation{
        .memory_type = kaju::BufferMemoryType::GPU_ONLY,
        .size = vertex_bytes,
        .usage = vk::BufferUsageFlagBits::eVertexBuffer | vk::BufferUsageFlagBits::eTransferDst,
        .sharing_mode = vk::SharingMode::eExclusive,
    };
    kaju::raii::Buffer vertex_buffer{device_manager, vertex_buffer_creation};
    vertex_buffer.write(mesh.vertices.data(), vertex_bytes, 0);

    // index buffer
    kaju::BufferCreationStruct index_buffer_creation{
        .memory_type = kaju::BufferMemoryType::CPU_TO_GPU,
        .size = index_bytes,
        .usage = vk::BufferUsageFlagBits::eIndexBuffer,
        .sharing_mode = vk::SharingMode::eExclusive,
    };
    kaju::raii::Buffer index_buffer{device_manager, index_buffer_creation};
    index_buffer.write(mesh.indices.data(), index_bytes, 0);

    // images
    auto image_data = kaju::load_image_from_file("../../images/tower.jpg");
    kaju::ImageCreationStruct tower_image_creation{
        .extent = {image_data.width, image_data.height},
        .format = vk::Format::eR8G8B8A8Srgb,
        .usage = vk::ImageUsageFlagBits::eSampled | vk::ImageUsageFlagBits::eTransferDst,
        .aspect = vk::ImageAspectFlagBits::eColor,
        .mip_levels = 1,
        .samples = vk::SampleCountFlagBits::e1,
    };
    kaju::raii::Image tower_image{device_manager, tower_image_creation};
    tower_image.write(image_data);
    device_manager.get_descriptor_manager()->image_set_temp = device_manager.get_descriptor_manager()->allocate_image_set();
    device_manager.get_descriptor_manager()->write_image_set(device_manager.get_descriptor_manager()->image_set_temp, 0, tower_image.get_view(), linear_sampler.get_sampler());

    // default pipeline
    kaju::raii::Pipeline pipeline{device_manager};
    pipeline.add_shader({.stage = vk::ShaderStageFlagBits::eVertex, .module = module, .entry = "vsMain"});
    pipeline.add_shader({.stage = vk::ShaderStageFlagBits::eFragment, .module = module, .entry = "fsMain"});

    const std::vector<vk::VertexInputBindingDescription> bindings = {kaju::Vertex::get_binding_description()};
    const auto attr_descriptions = kaju::Vertex::get_attribute_descriptions();
    const std::vector<vk::VertexInputAttributeDescription> attributes(attr_descriptions.begin(), attr_descriptions.end());
    const std::vector<vk::DescriptorSetLayout> desc_set_layouts = {
        device_manager.get_descriptor_manager()->get_frame_layout(),
        device_manager.get_descriptor_manager()->get_image_layout(),
        device_manager.get_descriptor_manager()->get_bindless_layout(),
    };

    kaju::PipelineCreationStruct pipeline_creation{
        .vertex_bindings = bindings,
        .vertex_attributes = attributes,
        .depth_test = true,
        .depth_write = true,
        .depth_format = surface_manager.get_surface(0)->get_swapchain()->get_depth_format(),
        .color_formats = {surface_manager.get_surface(0)->get_swapchain()->get_format()},
        .blend = {kaju::create_pipeline_blend_opaque()},
        .set_layouts = desc_set_layouts,
    };
    pipeline.build_pipeline(pipeline_creation);

    // it is safe to delete shader module after creating pipeline
    kaju::destroy_shader_module(device_manager.get_device(), module);

    while (!glfwWindowShouldClose(window))
    {
        glfwPollEvents();

        auto *curr_surface = surface_manager.get_surface(0);
        if (curr_surface->get_swapchain()->is_window_minimized())
        {
            glfwWaitEvents();
            continue;
        }

        renderer.draw(curr_surface, &pipeline, &vertex_buffer, &index_buffer, &mvp_ubo, (uint32_t)mesh.indices.size());
    }

    device_manager.wait_idle();

    glfwDestroyWindow(window);
    glfwTerminate();

    return EXIT_SUCCESS;
}