#pragma once

#include <vulkan/vulkan.hpp>
#include <GLFW/glfw3.h>

#include <string>
#include <vector>
#include <array>

#include "LDVconfig.hpp"
#include "LDVimage.hpp"

namespace lets {
    class Context;

    /**
    * Target image for renderer, can also be used to acquire image from window's swapchain
    * Noteable uses inside window and renderer classes.
    */
    struct AcquiredImage {
        vk::Image image;
        vk::ImageView view;
        vk::Extent2D extent;
        vk::Format format{vk::Format::eUndefined};
        vk::Semaphore wait;
        vk::Semaphore signal;
    };

    class Window {
    public:
        Window() = default;

        ~Window() = default;

        void create(Context *ctx, const std::string &title, int width, int height);

        void destroy();

        void resize(std::uint32_t width, std::uint32_t height);

        bool acquire(std::uint32_t frame_index, AcquiredImage &out);

        void present(vk::Queue queue);

        [[nodiscard]] GLFWwindow *get_window() const { return window_; }
        [[nodiscard]] vk::SurfaceKHR get_surface() const { return surface_; }
        [[nodiscard]] vk::SwapchainKHR get_swapchain() const { return swapchain_; }
        [[nodiscard]] vk::Format get_swapchain_format() const { return swapchain_format_; }
        [[nodiscard]] vk::Extent2D get_extent() const { return swapchain_extent_; }
        [[nodiscard]] std::uint32_t get_swapchain_image_count() const { return static_cast<std::uint32_t>(swapchain_images_.size()); }

    private:
        void create_window(int width, int height, const std::string &title);

        void create_surface();

        void create_swapchain(std::uint32_t width, std::uint32_t height);

        void create_sync_objects();

        void destroy_sync_objects();

        void destroy_swapchain_resources();

        void destroy_swapchain();

        void destroy_surface();

        void destroy_window();

        Context *context_{nullptr};
        GLFWwindow *window_{nullptr};
        int width_{0};
        int height_{0};

        vk::SurfaceKHR surface_{nullptr};
        vk::SwapchainKHR swapchain_{nullptr};
        vk::Format swapchain_format_{vk::Format::eUndefined};
        vk::Extent2D swapchain_extent_{};
        std::vector<vk::Image> swapchain_images_;
        std::vector<vk::ImageView> swapchain_views_;
        bool swapchain_dirty_{false};

        std::uint32_t image_index_{0};
        std::array<vk::Semaphore, frames_in_flight> image_available_{}; // per frame slot
        std::vector<vk::Semaphore> render_finished_;
    };
}
