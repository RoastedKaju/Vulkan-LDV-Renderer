#pragma once

#include <vulkan/vulkan.hpp>
#include <glm/glm.hpp>

#include <array>
#include <cstdint>

namespace kaju
{
    namespace config
    {
#ifdef NDEBUG
        inline constexpr bool ENABLE_VALIDATION_LAYERS = false;
#else
        inline constexpr bool ENABLE_VALIDATION_LAYERS = true;
#endif

        inline constexpr std::array instance_layers = {
            "VK_LAYER_KHRONOS_validation",
        };

        inline constexpr std::array instance_extensions = {
            "VK_EXT_debug_utils",
            "VK_KHR_surface",
            "VK_KHR_win32_surface",
        };

        struct SwapchainFeatures
        {
            vk::Format format = vk::Format::eB8G8R8A8Srgb;
            vk::ColorSpaceKHR color_space = vk::ColorSpaceKHR::eSrgbNonlinear;
            vk::PresentModeKHR present_mode = vk::PresentModeKHR::eFifo;
        };

        inline constexpr SwapchainFeatures swapchain_features{};

        inline constexpr std::uint32_t FRAMES_IN_FLIGHT = 2;
    } // namespace config

    // vertex
    struct Vertex
    {
        glm::vec3 position;
        glm::vec3 normal;
        glm::vec2 uv;

        inline static vk::VertexInputBindingDescription get_binding_description()
        {
            const vk::VertexInputBindingDescription binding_desc = {
                .binding = 0,
                .stride = sizeof(Vertex),
                .inputRate = vk::VertexInputRate::eVertex,
            };
            return binding_desc;
        }

        inline static std::array<vk::VertexInputAttributeDescription, 3> get_attribute_descriptions()
        {
            std::array<vk::VertexInputAttributeDescription, 3> attribute_desc = {
                {
                    {
                        .location = 0,
                        .binding = 0,
                        .format = vk::Format::eR32G32B32Sfloat,
                        .offset = offsetof(Vertex, position),
                    },
                    {
                        .location = 1,
                        .binding = 0,
                        .format = vk::Format::eR32G32B32Sfloat,
                        .offset = offsetof(Vertex, normal),
                    },
                    {
                        .location = 2,
                        .binding = 0,
                        .format = vk::Format::eR32G32Sfloat,
                        .offset = offsetof(Vertex, uv),
                    },
                },
            };

            return attribute_desc;
        }
    };

    // Uniform Buffer Object
    struct UBOModelViewProjection
    {
        glm::mat4 model;
        glm::mat4 view;
        glm::mat4 proj;
    };

    struct UBOColor
    {
        glm::vec3 color;
    };

} // namespace kaju
