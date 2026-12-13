#include "LDVimgui.hpp"

#include <imgui.h>
#include <backends/imgui_impl_vulkan.h>
#include <backends/imgui_impl_glfw.h>

#include "LDVcontext.hpp"
#include "LDVwindow.hpp"

namespace lets {
    namespace {
        void SetupImGuiGruvboxHardStyle() {
            ImGuiStyle &style = ImGui::GetStyle();
            ImVec4 *colors = style.Colors;

            style.WindowPadding = ImVec2(10.0f, 10.0f);
            style.FramePadding = ImVec2(6.0f, 4.0f);
            style.ItemSpacing = ImVec2(8.0f, 4.0f);
            style.ScrollbarSize = 14.0f;
            style.GrabMinSize = 12.0f;

            style.WindowRounding = 2.0f;
            style.FrameRounding = 2.0f;
            style.PopupRounding = 2.0f;
            style.ScrollbarRounding = 2.0f;
            style.GrabRounding = 2.0f;
            style.TabRounding = 2.0f;

            style.WindowBorderSize = 1.0f;
            style.FrameBorderSize = 1.0f;
            style.PopupBorderSize = 1.0f;

            // Text
            colors[ImGuiCol_Text] = ImVec4(0.92f, 0.86f, 0.70f, 1.00f); // #ebdbb2
            colors[ImGuiCol_TextDisabled] = ImVec4(0.57f, 0.51f, 0.45f, 1.00f); // #928374

            // Backgrounds
            colors[ImGuiCol_WindowBg] = ImVec4(0.11f, 0.13f, 0.13f, 1.00f); // #1d2021
            colors[ImGuiCol_ChildBg] = ImVec4(0.11f, 0.13f, 0.13f, 0.00f);
            colors[ImGuiCol_PopupBg] = ImVec4(0.11f, 0.13f, 0.13f, 0.95f);

            // Borders
            colors[ImGuiCol_Border] = ImVec4(0.31f, 0.29f, 0.27f, 1.00f); // #504945
            colors[ImGuiCol_BorderShadow] = ImVec4(0.00f, 0.00f, 0.00f, 0.00f);

            // Frames
            colors[ImGuiCol_FrameBg] = ImVec4(0.24f, 0.22f, 0.21f, 1.00f); // #3c3836
            colors[ImGuiCol_FrameBgHovered] = ImVec4(0.31f, 0.29f, 0.27f, 1.00f); // #504945
            colors[ImGuiCol_FrameBgActive] = ImVec4(0.40f, 0.36f, 0.33f, 1.00f); // #665c54

            // Title Bars
            colors[ImGuiCol_TitleBg] = ImVec4(0.11f, 0.13f, 0.13f, 1.00f);
            colors[ImGuiCol_TitleBgActive] = ImVec4(0.11f, 0.13f, 0.13f, 1.00f);
            colors[ImGuiCol_TitleBgCollapsed] = ImVec4(0.11f, 0.13f, 0.13f, 1.00f);

            // Menus
            colors[ImGuiCol_MenuBarBg] = ImVec4(0.15f, 0.14f, 0.13f, 1.00f); // #282828

            // Scrollbars
            colors[ImGuiCol_ScrollbarBg] = ImVec4(0.11f, 0.13f, 0.13f, 1.00f);
            colors[ImGuiCol_ScrollbarGrab] = ImVec4(0.31f, 0.29f, 0.27f, 1.00f);
            colors[ImGuiCol_ScrollbarGrabHovered] = ImVec4(0.40f, 0.36f, 0.33f, 1.00f);
            colors[ImGuiCol_ScrollbarGrabActive] = ImVec4(0.57f, 0.51f, 0.45f, 1.00f);

            // Interactables
            colors[ImGuiCol_CheckMark] = ImVec4(0.72f, 0.73f, 0.15f, 1.00f); // #b8bb26 (Green)
            colors[ImGuiCol_SliderGrab] = ImVec4(0.51f, 0.65f, 0.60f, 1.00f); // #83a598 (Blue)
            colors[ImGuiCol_SliderGrabActive] = ImVec4(0.55f, 0.73f, 0.67f, 1.00f);
            colors[ImGuiCol_Button] = ImVec4(0.31f, 0.29f, 0.27f, 1.00f);
            colors[ImGuiCol_ButtonHovered] = ImVec4(0.98f, 0.29f, 0.20f, 1.00f); // #fb4934 (Red)
            colors[ImGuiCol_ButtonActive] = ImVec4(0.80f, 0.20f, 0.15f, 1.00f);
            colors[ImGuiCol_Header] = ImVec4(0.24f, 0.22f, 0.21f, 1.00f);
            colors[ImGuiCol_HeaderHovered] = ImVec4(0.31f, 0.29f, 0.27f, 1.00f);
            colors[ImGuiCol_HeaderActive] = ImVec4(0.40f, 0.36f, 0.33f, 1.00f);

            // Tabs
            colors[ImGuiCol_Tab] = ImVec4(0.24f, 0.22f, 0.21f, 1.00f);
            colors[ImGuiCol_TabHovered] = ImVec4(0.31f, 0.29f, 0.27f, 1.00f);
            colors[ImGuiCol_TabSelected] = ImVec4(0.31f, 0.29f, 0.27f, 1.00f);

            // Misc
            colors[ImGuiCol_PlotLines] = ImVec4(0.98f, 0.74f, 0.18f, 1.00f); // #fabd2f (Yellow)
            colors[ImGuiCol_TextSelectedBg] = ImVec4(0.31f, 0.29f, 0.27f, 1.00f);
            colors[ImGuiCol_NavHighlight] = ImVec4(0.98f, 0.29f, 0.20f, 1.00f);

#ifdef IMGUI_HAS_DOCK
            colors[ImGuiCol_DockingPreview] = ImVec4(0.72f, 0.73f, 0.15f, 0.50f);
            colors[ImGuiCol_DockingEmptyBg] = ImVec4(0.11f, 0.13f, 0.13f, 1.00f);
#endif
        }
    }

    void ImGuiRenderer::create(Context *ctx, Window *window) {
        context_ = ctx;
        window_ = window;

        create_descriptor_pool();

        IMGUI_CHECKVERSION();
        ImGui::CreateContext();

        ImGuiIO &io = ImGui::GetIO();
        io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
        ImFont *karlaFont = io.Fonts->AddFontFromFileTTF("../vendor/imgui/misc/fonts/DroidSans.ttf", 16.0f);

        SetupImGuiGruvboxHardStyle();

        ImGui_ImplGlfw_InitForVulkan(window->handle(), true);

        const auto instance = ctx->get_instance();
        const auto physical_device = ctx->get_physical_device();
        const auto device = ctx->get_device();

        ImGui_ImplVulkan_InitInfo info{};

        info.ApiVersion = VK_API_VERSION_1_3;
        info.Instance = static_cast<VkInstance>(instance);
        info.PhysicalDevice = static_cast<VkPhysicalDevice>(physical_device);
        info.Device = static_cast<VkDevice>(device);

        info.QueueFamily = ctx->get_universal_queue_family();
        info.Queue = static_cast<VkQueue>(ctx->get_universal_queue());

        info.DescriptorPool = static_cast<VkDescriptorPool>(descriptor_pool_);

        info.MinImageCount = 2;
        info.ImageCount = window->get_swapchain_image_count();

        info.MinAllocationSize = 1024 * 1024;

        // Dynamic rendering
        info.UseDynamicRendering = true;

        info.PipelineInfoMain.MSAASamples = VK_SAMPLE_COUNT_1_BIT;

        color_format_ = static_cast<VkFormat>(window->get_swapchain_format());

        pipeline_rendering_info_ = {
            .sType = VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO,
            .colorAttachmentCount = 1,
            .pColorAttachmentFormats = &color_format_,
        };

        info.PipelineInfoMain.PipelineRenderingCreateInfo = pipeline_rendering_info_;

        if (!ImGui_ImplVulkan_Init(&info)) {
            throw std::runtime_error("Failed to initialize ImGui Vulkan backend");
        }
    }

    void ImGuiRenderer::destroy() {
        ImGui_ImplVulkan_Shutdown();
        ImGui_ImplGlfw_Shutdown();

        ImGui::DestroyContext();

        if (descriptor_pool_) {
            context_->get_device().destroyDescriptorPool(descriptor_pool_);
            descriptor_pool_ = nullptr;
        }

        context_ = nullptr;
        window_ = nullptr;
    }

    void ImGuiRenderer::create_descriptor_pool() {
        const auto device = context_->get_device();

        constexpr std::array pool_sizes{
            vk::DescriptorPoolSize{
                .type = vk::DescriptorType::eSampledImage,
                .descriptorCount = 128,
            },
            vk::DescriptorPoolSize{
                .type = vk::DescriptorType::eSampler,
                .descriptorCount = 128,
            },
        };

        const vk::DescriptorPoolCreateInfo info{
            .flags = vk::DescriptorPoolCreateFlagBits::eFreeDescriptorSet,
            .maxSets = 128,
            .poolSizeCount = static_cast<uint32_t>(pool_sizes.size()),
            .pPoolSizes = pool_sizes.data(),
        };

        descriptor_pool_ = device.createDescriptorPool(info);
    }
}
