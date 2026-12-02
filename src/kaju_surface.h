#pragma once

#include <vulkan/vulkan.hpp>

#include <cstdint>
#include <vector>
#include <memory>

namespace kaju
{
    namespace raii
    {
        class DeviceManager;
        class Surface;
        class Swapchain;
        class Image;

        struct SurfaceManagerCreationStruct
        {
            vk::Format swapchain_format = vk::Format::eB8G8R8A8Srgb;
            vk::ColorSpaceKHR swapchain_color_space = vk::ColorSpaceKHR::eSrgbNonlinear;
            vk::PresentModeKHR swapchain_present_mode = vk::PresentModeKHR::eFifo;
        };

#pragma region SurfaceManager
        class SurfaceManager
        {
        public:
            SurfaceManager(DeviceManager &device_manager);
            ~SurfaceManager();

            SurfaceManager(const SurfaceManager &) = delete;
            SurfaceManager &operator=(const SurfaceManager &) = delete;

            bool surface_supports_present(vk::SurfaceKHR surface);
            // this is like add viewport from OGL, requires initial framebuffer width and height
            std::size_t add_surface(VkSurfaceKHR surface, std::uint32_t w, std::uint32_t h);

            DeviceManager *get_device_manager() const { return device_manager_; }
            const std::vector<std::unique_ptr<Surface>> &get_surfaces() const { return surfaces_; }
            Surface *get_surface(const std::size_t index) { return surfaces_.at(index).get(); }

        private:
            DeviceManager *device_manager_;

            // list of surfaces tracked by manager
            std::vector<std::unique_ptr<Surface>> surfaces_;
        };
#pragma endregion SurfaceManager

#pragma region Surface
        class Surface
        {
        public:
            Surface(SurfaceManager &surface_manager, vk::SurfaceKHR surface, std::uint32_t width, std::uint32_t height);
            ~Surface();

            Surface(const Surface &) = delete;
            Surface &operator=(const Surface &) = delete;

            void destroy_surface();

            SurfaceManager *get_surface_manager() const { return surface_manager_; }
            vk::SurfaceKHR get_surface() const { return surface_; }
            Swapchain *get_swapchain() { return swapchain_.get(); }

        private:
            SurfaceManager *surface_manager_;

            vk::SurfaceKHR surface_;
            std::unique_ptr<Swapchain> swapchain_;
        };
#pragma endregion Surface

#pragma region Swapchain
        class Swapchain
        {
        public:
            Swapchain(Surface &surface, std::uint32_t width, std::uint32_t height);
            ~Swapchain();

            Swapchain(const Swapchain &) = delete;
            Swapchain &operator=(const Swapchain &) = delete;

            Swapchain(Swapchain &&) = delete;
            Swapchain &operator=(Swapchain &&) = delete;

            vk::Result acquire_next_image(std::uint32_t frame_slot, std::uint32_t &out_image_index);
            vk::Result present(vk::Queue queue, std::uint32_t image_index);
            void on_framebuffer_resized(std::uint32_t width, std::uint32_t height);
            void request_swapchain_recreate() { swapchain_needs_recreate_ = true; }
            bool needs_swapchain_recreate() const { return swapchain_needs_recreate_; }
            bool is_window_minimized() const;
            bool recreate_swapchain();

            vk::SwapchainKHR get_swapchain() const { return swapchain_; }
            vk::Format get_format() const { return swapchain_format_; }
            vk::ColorSpaceKHR get_color_space() const { return swapchain_color_space_; }
            vk::PresentModeKHR get_present_mode() const { return swapchain_present_mode_; }
            vk::Extent2D get_extent() const { return swapchain_extent_; }
            vk::Extent2D get_framebuffer_size() const { return framebuffer_size_; }
            const std::vector<vk::Image> &get_images() const { return swapchain_images_; }
            const std::vector<vk::ImageView> &get_views() const { return swapchain_image_views_; }
            vk::Semaphore get_acquire_semaphore(std::size_t image_index) const { return acquire_semaphores_.at(image_index); }
            vk::Semaphore get_render_done_semaphore(std::size_t image_index) const { return render_done_semaphores_.at(image_index); }
            vk::Image get_image(std::size_t index) const { return swapchain_images_.at(index); }
            vk::ImageView get_image_view(std::size_t index) const { return swapchain_image_views_.at(index); }
            vk::Image get_depth_image() const;
            vk::ImageView get_depth_view() const;
            vk::Format get_depth_format() const;

        private:
            static vk::SwapchainKHR create_swapchain(vk::PhysicalDevice physical_device,
                                                     vk::Device device, vk::SurfaceKHR surface,
                                                     vk::Format &out_format, vk::ColorSpaceKHR &out_color_space,
                                                     vk::PresentModeKHR &out_present_mode, vk::Extent2D &out_extent,
                                                     vk::SwapchainKHR old_swapchain = nullptr,
                                                     vk::Extent2D frame_buffer_size = vk::Extent2D(0, 0));
            static std::vector<vk::Image> get_swapchain_images(vk::Device device, vk::SwapchainKHR swapchain);
            static std::vector<vk::ImageView> create_swapchain_image_views(vk::Device device, const std::vector<vk::Image> &images, vk::Format format);
            static void create_swapchain_semaphores(vk::Device device,
                                                    std::vector<vk::Semaphore> &out_acquire,
                                                    std::vector<vk::Semaphore> &out_render_done,
                                                    const std::size_t swapchain_image_count);
            static void destroy_swapchain_semaphores(vk::Device device,
                                                     std::vector<vk::Semaphore> &out_acquire,
                                                     std::vector<vk::Semaphore> &out_render_done);
            static void destroy_swapchain_image_views(vk::Device device, std::vector<vk::ImageView> &views);
            static void destroy_swapchain(vk::Device device, vk::SwapchainKHR swapchain);
            static vk::Format find_depth_format(vk::PhysicalDevice device);

            void create_depth_image();

            Surface *surface_;

            vk::SwapchainKHR swapchain_;
            vk::Format swapchain_format_;
            vk::ColorSpaceKHR swapchain_color_space_;
            vk::PresentModeKHR swapchain_present_mode_;
            vk::Extent2D swapchain_extent_; // the size you have
            vk::Extent2D framebuffer_size_; // the size you want
            bool swapchain_needs_recreate_ = false;
            std::vector<vk::Image> swapchain_images_;
            std::vector<vk::ImageView> swapchain_image_views_;
            std::vector<vk::Semaphore> acquire_semaphores_;     // max frames in flight
            std::vector<vk::Semaphore> render_done_semaphores_; // one per swapchain image
            std::unique_ptr<Image> depth_image_{nullptr};
        };
#pragma endregion Swapchain
    } // namespace raii

} // namespace kaju
