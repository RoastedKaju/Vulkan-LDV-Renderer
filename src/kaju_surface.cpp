#include <kaju_surface.h>
#include <kaju_device_manager.h>
#include <kaju_config.h>
#include <kaju_image.h>

#include <iostream>

namespace kaju
{
    namespace raii
    {
#pragma region SurfaceManager
        SurfaceManager::SurfaceManager(DeviceManager &device_manager)
        {
            device_manager_ = &device_manager;
        }

        SurfaceManager::~SurfaceManager()
        {
            for (auto &surface : surfaces_)
            {
                surface.reset();
            }
        }

        bool SurfaceManager::surface_supports_present(vk::SurfaceKHR surface)
        {
            const auto physical_device = device_manager_->get_physical_device();
            const auto universal_queue_family = device_manager_->get_universal_queue_family();
            return physical_device.getSurfaceSupportKHR(universal_queue_family, surface) != VK_FALSE;
        }

        std::size_t SurfaceManager::add_surface(VkSurfaceKHR surface, std::uint32_t width, std::uint32_t height)
        {
            if (!surface_supports_present(surface))
            {
                std::cerr << "Surface does not support present\n";
                return std::numeric_limits<std::size_t>::max();
            }
            surfaces_.push_back(std::make_unique<Surface>(*this, surface, width, height));
            return surfaces_.size() - 1;
        }
#pragma endregion SurfaceManager

#pragma region Surface
        Surface::Surface(SurfaceManager &surface_manager, vk::SurfaceKHR surface, std::uint32_t width, std::uint32_t height)
        {
            surface_manager_ = &surface_manager;
            surface_ = surface;

            swapchain_ = std::make_unique<Swapchain>(*this, width, height);
        }

        Surface::~Surface()
        {
            swapchain_.reset();
            destroy_surface();
        }

        void Surface::destroy_surface()
        {
            if (surface_)
            {
                const auto device_manager = surface_manager_->get_device_manager();
                const auto instance = device_manager->get_instance();
                instance.destroySurfaceKHR(surface_);
                std::cout << "Surface destroyed\n";
            }
        }
#pragma endregion Surface

#pragma region Swapchain
        Swapchain::Swapchain(Surface &surface, std::uint32_t width, std::uint32_t height)
        {
            surface_ = &surface;
            const auto surface_manager = surface_->get_surface_manager();
            const auto device_manager = surface_manager->get_device_manager();
            const auto physical_device = device_manager->get_physical_device();
            const auto device = device_manager->get_device();

            // optional for non-windows
            framebuffer_size_ = {width, height};

            swapchain_ = create_swapchain(physical_device,
                                          device,
                                          surface_->get_surface(),
                                          swapchain_format_,
                                          swapchain_color_space_,
                                          swapchain_present_mode_,
                                          swapchain_extent_,
                                          nullptr,
                                          framebuffer_size_);
            swapchain_images_ = get_swapchain_images(device, swapchain_);
            swapchain_image_views_ = create_swapchain_image_views(device, swapchain_images_, swapchain_format_);
            create_swapchain_semaphores(device, acquire_semaphores_, render_done_semaphores_, swapchain_images_.size());

            create_depth_image();
        }

        Swapchain::~Swapchain()
        {
            if (depth_image_)
            {
                delete depth_image_;
                depth_image_ = nullptr;
            }

            if (!swapchain_)
            {
                return;
            }

            const auto surface_manager = surface_->get_surface_manager();
            const auto device_manager = surface_manager->get_device_manager();
            const auto device = device_manager->get_device();

            destroy_swapchain_semaphores(device, acquire_semaphores_, render_done_semaphores_);
            destroy_swapchain_image_views(device, swapchain_image_views_);
            destroy_swapchain(device, swapchain_);

            swapchain_ = nullptr;
        }

        vk::Result Swapchain::acquire_next_image(std::uint32_t frame_slot, std::uint32_t &out_image_index)
        {
            const auto surface_manager = surface_->get_surface_manager();
            const auto device = surface_manager->get_device_manager()->get_device();
            return device.acquireNextImageKHR(swapchain_, UINT64_MAX, acquire_semaphores_[frame_slot], nullptr, &out_image_index);
        }

        vk::Result Swapchain::present(vk::Queue queue, std::uint32_t image_index)
        {
            vk::PresentInfoKHR info{
                .waitSemaphoreCount = 1,
                .pWaitSemaphores = &render_done_semaphores_[image_index],
                .swapchainCount = 1,
                .pSwapchains = &swapchain_,
                .pImageIndices = &image_index,
            };

            return queue.presentKHR(&info);
        }

        void Swapchain::on_framebuffer_resized(std::uint32_t width, std::uint32_t height)
        {
            if (width == framebuffer_size_.width && height == framebuffer_size_.height)
            {
                return; // no change, so no recreate
            }

            framebuffer_size_ = {width, height}; // optional, the swapchain can get the extent from surface on windows
            swapchain_needs_recreate_ = true;
        }

        bool Swapchain::is_window_minimized() const
        {
            return framebuffer_size_.width == 0 || framebuffer_size_.height == 0;
        }

        bool Swapchain::recreate_swapchain()
        {
            if (is_window_minimized())
            {
                return false;
            }

            const auto surface_manager = surface_->get_surface_manager();
            const auto device_manager = surface_manager->get_device_manager();
            const auto physical_device = device_manager->get_physical_device();
            const auto device = device_manager->get_device();

            device_manager->wait_idle();

            // destroy old depth image
            delete depth_image_;

            // destroy old swapchain resources
            destroy_swapchain_semaphores(device, acquire_semaphores_, render_done_semaphores_);
            destroy_swapchain_image_views(device, swapchain_image_views_);

            const vk::SwapchainKHR old_swapchain = swapchain_;
            vk::Format old_format = swapchain_format_;

            swapchain_ = create_swapchain(physical_device, device, surface_->get_surface(),
                                          swapchain_format_, swapchain_color_space_,
                                          swapchain_present_mode_, swapchain_extent_,
                                          old_swapchain,
                                          framebuffer_size_);
            destroy_swapchain(device, old_swapchain);

            create_depth_image();

            // recreate resources for new swapchain
            swapchain_images_ = get_swapchain_images(device, swapchain_);
            swapchain_image_views_ = create_swapchain_image_views(device, swapchain_images_, swapchain_format_);
            create_swapchain_semaphores(device, acquire_semaphores_, render_done_semaphores_, swapchain_images_.size());

            if (swapchain_format_ != old_format)
            {
                std::cerr << "Swapchain format changed, pipelines need rebuilding\n";
            }

            swapchain_needs_recreate_ = false;
            return true;
        }

        vk::Image Swapchain::get_depth_image() const
        {
            return depth_image_->get_image();
        }

        vk::ImageView Swapchain::get_depth_view() const
        {
            return depth_image_->get_view();
        }

        vk::Format Swapchain::get_depth_format() const
        {
            return depth_image_->get_format();
        }

        vk::SwapchainKHR Swapchain::create_swapchain(vk::PhysicalDevice physical_device,
                                                     vk::Device device, vk::SurfaceKHR surface,
                                                     vk::Format &out_format, vk::ColorSpaceKHR &out_color_space,
                                                     vk::PresentModeKHR &out_present_mode, vk::Extent2D &out_extent,
                                                     vk::SwapchainKHR old_swapchain,
                                                     vk::Extent2D frame_buffer_size)
        {
            // choose format
            std::vector<vk::SurfaceFormatKHR> available_formats = physical_device.getSurfaceFormatsKHR(surface);
            vk::SurfaceFormatKHR selected_format = available_formats.at(0);
            for (const auto &format : available_formats)
            {
                if (format.format == config::swapchain_features.format && format.colorSpace == config::swapchain_features.color_space)
                {
                    selected_format = format;
                    break;
                }
            }

            // choose present mode
            std::vector<vk::PresentModeKHR> available_present_modes = physical_device.getSurfacePresentModesKHR(surface);
            vk::PresentModeKHR selected_present_mode = vk::PresentModeKHR::eFifo;
            for (const auto &present_mode : available_present_modes)
            {
                if (present_mode == config::swapchain_features.present_mode)
                {
                    selected_present_mode = present_mode;
                    break;
                }
            }

            // choose swap extent
            auto surface_caps = physical_device.getSurfaceCapabilitiesKHR(surface);
            vk::Extent2D swap_extent;
            if (surface_caps.currentExtent.width != std::numeric_limits<std::uint32_t>::max())
            {
                swap_extent = surface_caps.currentExtent;
            }
            else
            {
                // incase the surface does not provide swapchain extent, use the frame buffer size provided
                swap_extent = {std::clamp(frame_buffer_size.width, surface_caps.minImageExtent.width, surface_caps.maxImageExtent.width),
                               std::clamp(frame_buffer_size.height, surface_caps.minImageExtent.height, surface_caps.maxImageExtent.height)};
            }

            // choose min image count
            auto min_image_count = std::max(3u, surface_caps.minImageCount);
            if ((surface_caps.maxImageCount > 0) && (surface_caps.maxImageCount < min_image_count))
            {
                min_image_count = surface_caps.maxImageCount;
            }

            vk::SwapchainCreateInfoKHR create_info{
                .surface = surface,
                .minImageCount = min_image_count,
                .imageFormat = selected_format.format,
                .imageColorSpace = selected_format.colorSpace,
                .imageExtent = swap_extent,
                .imageArrayLayers = 1,
                .imageUsage = vk::ImageUsageFlagBits::eColorAttachment,
                .imageSharingMode = vk::SharingMode::eExclusive,
                .preTransform = surface_caps.currentTransform,
                .compositeAlpha = vk::CompositeAlphaFlagBitsKHR::eOpaque,
                .presentMode = selected_present_mode,
                .clipped = true,
                .oldSwapchain = old_swapchain,
            };

            vk::SwapchainKHR swapchain = device.createSwapchainKHR(create_info);
            if (!swapchain)
            {
                std::cerr << "Failed to create swapchain\n";
                return nullptr;
            }

            std::cout << "Swapchain created with ";
            std::cout << "extent: " << swap_extent.width << 'x' << swap_extent.height << '\n';

            out_format = selected_format.format;
            out_color_space = selected_format.colorSpace;
            out_present_mode = selected_present_mode;
            out_extent = swap_extent;

            return swapchain;
        }

        std::vector<vk::Image> Swapchain::get_swapchain_images(vk::Device device, vk::SwapchainKHR swapchain)
        {
            return device.getSwapchainImagesKHR(swapchain);
        }

        std::vector<vk::ImageView> Swapchain::create_swapchain_image_views(vk::Device device, const std::vector<vk::Image> &images, vk::Format format)
        {
            std::vector<vk::ImageView> swapchain_views;

            vk::ImageViewCreateInfo create_info{
                .viewType = vk::ImageViewType::e2D,
                .format = format,
                .subresourceRange = {
                    .aspectMask = vk::ImageAspectFlagBits::eColor,
                    .baseMipLevel = 0,
                    .levelCount = 1,
                    .baseArrayLayer = 0,
                    .layerCount = 1,
                },
            };

            for (auto &image : images)
            {
                create_info.image = image;
                swapchain_views.push_back(device.createImageView(create_info));
            }

            std::cout << "Swapchain image views created, total count: " << images.size() << '\n';
            return swapchain_views;
        }

        void Swapchain::create_swapchain_semaphores(vk::Device device,
                                                    std::vector<vk::Semaphore> &out_acquire,
                                                    std::vector<vk::Semaphore> &out_render_done,
                                                    const std::size_t swapchain_image_count)
        {
            if (!device)
            {
                return;
            }

            vk::SemaphoreCreateInfo create_info{};

            // creating acquire semaphores
            out_acquire.reserve(config::FRAMES_IN_FLIGHT);
            for (uint32_t i = 0; i < config::FRAMES_IN_FLIGHT; ++i)
            {
                out_acquire.push_back(device.createSemaphore(create_info));
            }
            // creating render done semaphores
            out_render_done.reserve(swapchain_image_count);
            for (uint32_t i = 0; i < swapchain_image_count; ++i)
            {
                out_render_done.push_back(device.createSemaphore(create_info));
            }
        }

        void Swapchain::destroy_swapchain_semaphores(vk::Device device,
                                                     std::vector<vk::Semaphore> &out_acquire,
                                                     std::vector<vk::Semaphore> &out_render_done)
        {
            if (!device)
            {
                return;
            }
            for (auto semaphore : out_acquire)
            {
                device.destroySemaphore(semaphore);
            }
            for (auto semaphore : out_render_done)
            {
                device.destroySemaphore(semaphore);
            }
            out_acquire.clear();
            out_render_done.clear();
        }

        void Swapchain::destroy_swapchain_image_views(vk::Device device, std::vector<vk::ImageView> &views)
        {
            for (const auto &view : views)
            {
                device.destroyImageView(view);
            }
            std::cout << "Swapchain image views destroyed, total count: " << views.size() << "\n";
            views.clear();
        }

        void Swapchain::destroy_swapchain(vk::Device device, vk::SwapchainKHR swapchain)
        {
            if (swapchain)
            {
                device.destroySwapchainKHR(swapchain);
                std::cout << "Swapchain destroyed\n";
            }
        }

        vk::Format Swapchain::find_depth_format(vk::PhysicalDevice device)
        {
            const vk::Format candidates[] = {
                vk::Format::eD32Sfloat,
                vk::Format::eD32SfloatS8Uint,
                vk::Format::eD24UnormS8Uint,
            };
            for (vk::Format f : candidates)
            {
                auto props = device.getFormatProperties(f);
                if (props.optimalTilingFeatures & vk::FormatFeatureFlagBits::eDepthStencilAttachment)
                {
                    return f;
                }
            }
            return vk::Format::eUndefined;
        }

        void Swapchain::create_depth_image()
        {
            auto device_manager = surface_->get_surface_manager()->get_device_manager();

            ImageCreationStruct depth_creation{
                .extent = swapchain_extent_,
                .format = find_depth_format(device_manager->get_physical_device()),
                .usage = vk::ImageUsageFlagBits::eDepthStencilAttachment,
                .aspect = vk::ImageAspectFlagBits::eDepth,
                .mip_levels = 1,
                .samples = vk::SampleCountFlagBits::e1,
            };

            depth_image_ = new Image(*device_manager, depth_creation);
        }

#pragma endregion Swapchain
    } // namespace raii

} // namespace kaju