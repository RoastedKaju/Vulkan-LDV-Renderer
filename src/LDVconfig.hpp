#pragma once

#include <vulkan/vulkan.hpp>
#include <glm/glm.hpp>

namespace lets {
    inline constexpr bool validation_enabled = true;
    inline constexpr std::uint32_t frames_in_flight = 2;

    struct Vertex {
        glm::vec3 pos;
        glm::vec3 normal;
        glm::vec3 color;
        glm::vec2 texCoord;

        static std::vector<vk::VertexInputBindingDescription> bindings() {
            return {{.binding = 0, .stride = sizeof(Vertex), .inputRate = vk::VertexInputRate::eVertex}};
        }

        static std::vector<vk::VertexInputAttributeDescription> attributes() {
            return {
                {.location = 0, .binding = 0, .format = vk::Format::eR32G32B32Sfloat, .offset = offsetof(Vertex, pos)},
                {.location = 1, .binding = 0, .format = vk::Format::eR32G32B32Sfloat, .offset = offsetof(Vertex, normal)},
                {.location = 2, .binding = 0, .format = vk::Format::eR32G32B32Sfloat, .offset = offsetof(Vertex, color)},
                {.location = 3, .binding = 0, .format = vk::Format::eR32G32Sfloat, .offset = offsetof(Vertex, texCoord)},
            };
        }
    };
}
