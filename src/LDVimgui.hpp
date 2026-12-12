#pragma once

#include <vulkan/vulkan.hpp>

namespace lets {
    class Context;
    class Window;

    class ImGuiRenderer {
    public:
        void create(Context *ctx, Window *window);

        void destroy();

    private:
        void create_descriptor_pool();

        Context *context_{nullptr};
        Window *window_{nullptr};

        vk::DescriptorPool descriptor_pool_{nullptr};
        VkFormat color_format_{VK_FORMAT_UNDEFINED};
        VkPipelineRenderingCreateInfo pipeline_rendering_info_{.sType = VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO};
    };
}
