#include "LDVwindow.hpp"

#include <print>
#include <algorithm>

#include "LDVcontext.hpp"

namespace lets {
    void Window::create(Context *ctx, const std::string &title, const int width, const int height) {
        context_ = ctx;
        width_ = width;
        height_ = height;

        create_window(width, height, title);
        create_surface();
        create_swapchain(static_cast<uint32_t>(width), static_cast<uint32_t>(height));
        create_sync_objects();
    }

    void Window::destroy() {
        destroy_sync_objects();
        destroy_swapchain_resources();
        destroy_swapchain();
        destroy_surface();
        destroy_window();
    }

    void Window::resize(const std::uint32_t width, const std::uint32_t height) {
        const auto device = context_->get_device();
        device.waitIdle();
        create_swapchain(width, height);
    }

    bool Window::acquire(const std::uint32_t frame_index, AcquiredImage &out) {
        const auto device = context_->get_device();

        // use the framebuffer size, it is what the swapchain extent must match
        int width = 0;
        int height = 0;
        glfwGetFramebufferSize(window_, &width, &height);
        if (width == 0 || height == 0) {
            glfwPollEvents();
            return false; // minimized
        }

        const bool is_width_equal = static_cast<std::uint32_t>(width) == swapchain_extent_.width;
        const bool is_height_equal = static_cast<std::uint32_t>(height) == swapchain_extent_.height;

        if (swapchain_dirty_ || !is_width_equal || !is_height_equal) {
            width_ = width;
            height_ = height;
            resize(static_cast<std::uint32_t>(width), static_cast<std::uint32_t>(height));
            swapchain_dirty_ = false;
        }

        const vk::Semaphore image_available = image_available_[frame_index];

        const auto acquired = device.acquireNextImageKHR(swapchain_, UINT64_MAX, image_available);
        if (acquired.result == vk::Result::eErrorOutOfDateKHR) {
            swapchain_dirty_ = true;
            return false;
        }

        if (acquired.result != vk::Result::eSuccess && acquired.result != vk::Result::eSuboptimalKHR) {
            vk::detail::throwResultException(acquired.result, "Failed to acquire swapchain image.");
        }

        image_index_ = acquired.value;
        if (acquired.result == vk::Result::eSuboptimalKHR) {
            // image is still usable and the semaphore is signaled, rebuild next frame
            swapchain_dirty_ = true;
        }

        out.image = swapchain_images_[image_index_];
        out.view = swapchain_views_[image_index_];
        out.extent = swapchain_extent_;
        out.format = swapchain_format_;
        out.wait = image_available;
        out.signal = render_finished_[image_index_];
        return true;
    }

    void Window::present(const vk::Queue queue) {
        const vk::Semaphore wait = render_finished_[image_index_];

        const vk::PresentInfoKHR info{
            .waitSemaphoreCount = 1,
            .pWaitSemaphores = &wait,
            .swapchainCount = 1,
            .pSwapchains = &swapchain_,
            .pImageIndices = &image_index_,
        };

        try {
            const vk::Result result = queue.presentKHR(info);
            if (result == vk::Result::eSuboptimalKHR) {
                swapchain_dirty_ = true;
            }
        } catch (const vk::OutOfDateKHRError &) {
            swapchain_dirty_ = true;
        }
    }

    void Window::create_window(const int width, const int height, const std::string &title) {
        window_ = glfwCreateWindow(width, height, title.c_str(), nullptr, nullptr);
    }

    void Window::create_surface() {
        const vk::Instance instance = context_->get_instance();
        VkSurfaceKHR surface = VK_NULL_HANDLE;
        glfwCreateWindowSurface(instance, window_, nullptr, &surface);
        surface_ = surface;
    }

    void Window::create_swapchain(const std::uint32_t width, const std::uint32_t height) {
        const auto physical_device = context_->get_physical_device();
        const auto device = context_->get_device();

        const auto caps = physical_device.getSurfaceCapabilitiesKHR(surface_);

        vk::Extent2D extent = caps.currentExtent;
        if (extent.width == 0xFFFFFFFF) {
            extent.width = std::clamp(width, caps.minImageExtent.width, caps.maxImageExtent.width);
            extent.height = std::clamp(height, caps.minImageExtent.height, caps.maxImageExtent.height);
        }
        if (extent.width == 0 || extent.height == 0) {
            return; // minimized
        }

        // prefer an sRGB format
        const auto formats = physical_device.getSurfaceFormatsKHR(surface_);
        vk::SurfaceFormatKHR chosen = formats.at(0);
        for (const auto format: formats) {
            if (format.format == vk::Format::eB8G8R8A8Srgb && format.colorSpace == vk::ColorSpaceKHR::eSrgbNonlinear) {
                chosen = format;
                break;
            }
        }

        std::uint32_t image_count = std::max(caps.minImageCount + 1, 2u);
        if (caps.maxImageCount > 0) {
            image_count = std::min(image_count, caps.maxImageCount);
        }

        const vk::SwapchainKHR old_swapchain = swapchain_;
        destroy_swapchain_resources();

        const vk::SwapchainCreateInfoKHR info{
            .surface = surface_,
            .minImageCount = image_count,
            .imageFormat = chosen.format,
            .imageColorSpace = chosen.colorSpace,
            .imageExtent = extent,
            .imageArrayLayers = 1,
            .imageUsage = vk::ImageUsageFlagBits::eColorAttachment,
            .imageSharingMode = vk::SharingMode::eExclusive,
            .preTransform = caps.currentTransform,
            .compositeAlpha = vk::CompositeAlphaFlagBitsKHR::eOpaque,
            .presentMode = vk::PresentModeKHR::eFifo, // vsync, always available
            .clipped = VK_TRUE,
            .oldSwapchain = old_swapchain,
        };

        swapchain_ = device.createSwapchainKHR(info);
        if (old_swapchain) {
            device.destroySwapchainKHR(old_swapchain);
        }

        swapchain_format_ = chosen.format;
        swapchain_extent_ = extent;
        swapchain_images_ = device.getSwapchainImagesKHR(swapchain_);

        for (const vk::Image image: swapchain_images_) {
            vk::ImageViewCreateInfo view_info{
                .image = image,
                .viewType = vk::ImageViewType::e2D,
                .format = chosen.format,
                .subresourceRange = {
                    .aspectMask = vk::ImageAspectFlagBits::eColor,
                    .levelCount = 1,
                    .layerCount = 1,
                },
            };
            swapchain_views_.push_back(device.createImageView(view_info));
        }

        // one "render finished" semaphore per swapchain image, present waits on it.
        for (std::size_t i = 0; i < swapchain_images_.size(); ++i) {
            render_finished_.push_back(device.createSemaphore(vk::SemaphoreCreateInfo{}));
        }
    }

    void Window::create_sync_objects() {
        const auto device = context_->get_device();
        for (vk::Semaphore &semaphore: image_available_) {
            semaphore = device.createSemaphore(vk::SemaphoreCreateInfo{});
        }
    }

    void Window::destroy_sync_objects() {
        const auto device = context_->get_device();
        for (vk::Semaphore &semaphore: image_available_) {
            if (semaphore) {
                device.destroySemaphore(semaphore);
                semaphore = nullptr;
            }
        }
    }

    void Window::destroy_swapchain_resources() {
        const auto device = context_->get_device();
        for (const vk::ImageView view: swapchain_views_) {
            device.destroyImageView(view);
        }
        swapchain_views_.clear();

        for (const vk::Semaphore semaphore: render_finished_) {
            device.destroySemaphore(semaphore);
        }
        render_finished_.clear();
    }

    void Window::destroy_swapchain() {
        if (swapchain_) {
            const auto device = context_->get_device();
            device.destroySwapchainKHR(swapchain_);
            swapchain_ = nullptr;
        }
    }

    void Window::destroy_surface() {
        if (surface_) {
            const auto instance = context_->get_instance();
            instance.destroySurfaceKHR(surface_);
            surface_ = nullptr;
        }
    }

    void Window::destroy_window() {
        if (window_) {
            glfwDestroyWindow(window_);
            window_ = nullptr;
        }
    }
}
