#include <kaju_image.h>
#include <kaju_device_manager.h>
#include <kaju_buffer.h>

#include <stb_image.h>

#include <iostream>
#include <utility>

namespace kaju
{
    namespace raii
    {
        Image::Image(DeviceManager &device_manager, const ImageCreationStruct &creation)
        {
            device_manager_ = &device_manager;
            creation_ = creation;

            create();
        }

        Image::~Image()
        {
            destroy();
        }

        Image::Image(Image &&other) noexcept : device_manager_(std::exchange(other.device_manager_, nullptr)),
                                               creation_(other.creation_),
                                               image_(std::exchange(other.image_, nullptr)),
                                               view_(std::exchange(other.view_, nullptr)),
                                               allocation_(std::exchange(other.allocation_, nullptr))
        {
        }

        Image &Image::operator=(Image &&other) noexcept
        {
            if (this != &other)
            {
                destroy(); // release whatever we currently own

                device_manager_ = std::exchange(other.device_manager_, nullptr);
                creation_ = other.creation_;
                image_ = std::exchange(other.image_, nullptr);
                view_ = std::exchange(other.view_, nullptr);
                allocation_ = std::exchange(other.allocation_, nullptr);
            }
            return *this;
        }

        void Image::write(const ImageData &data)
        {
            const auto device = device_manager_->get_device();

            BufferCreationStruct staging_creation{
                .memory_type = BufferMemoryType::CPU_TO_GPU,
                .size = data.size(),
                .usage = vk::BufferUsageFlagBits::eTransferSrc,
            };
            Buffer staging{*device_manager_, staging_creation};
            staging.write(data.pixels.data(), data.size());

            // one time pool and command buffer
            vk::CommandPool pool = device.createCommandPool({
                .flags = vk::CommandPoolCreateFlagBits::eTransient,
                .queueFamilyIndex = device_manager_->get_universal_queue_family(),
            });

            vk::CommandBufferAllocateInfo cmd_alloc_info{
                .commandPool = pool,
                .level = vk::CommandBufferLevel::ePrimary,
                .commandBufferCount = 1,
            };
            vk::CommandBuffer cmd = device.allocateCommandBuffers(cmd_alloc_info).at(0);

            cmd.begin({.flags = vk::CommandBufferUsageFlagBits::eOneTimeSubmit});

            const vk::ImageSubresourceRange range{creation_.aspect, 0, creation_.mip_levels, 0, 1};
            // undefined -> transfer dst
            vk::ImageMemoryBarrier2 to_transfer{
                .srcStageMask = vk::PipelineStageFlagBits2::eNone,
                .srcAccessMask = {},
                .dstStageMask = vk::PipelineStageFlagBits2::eTransfer,
                .dstAccessMask = vk::AccessFlagBits2::eTransferWrite,
                .oldLayout = vk::ImageLayout::eUndefined,
                .newLayout = vk::ImageLayout::eTransferDstOptimal,
                .srcQueueFamilyIndex = vk::QueueFamilyIgnored,
                .dstQueueFamilyIndex = vk::QueueFamilyIgnored,
                .image = image_,
                .subresourceRange = range,
            };
            cmd.pipelineBarrier2({.imageMemoryBarrierCount = 1, .pImageMemoryBarriers = &to_transfer});

            // copy staging buffer -> image (mip 0)
            vk::BufferImageCopy region{
                .bufferOffset = 0,
                .bufferRowLength = 0, // 0 = tightly packed
                .bufferImageHeight = 0,
                .imageSubresource = {creation_.aspect, 0, 0, 1},
                .imageOffset = {0, 0, 0},
                .imageExtent = {creation_.extent.width, creation_.extent.height, 1},
            };
            cmd.copyBufferToImage(staging.get_buffer(), image_, vk::ImageLayout::eTransferDstOptimal, region);

            // transfer dst -> shader read
            vk::ImageMemoryBarrier2 to_shader{
                .srcStageMask = vk::PipelineStageFlagBits2::eTransfer,
                .srcAccessMask = vk::AccessFlagBits2::eTransferWrite,
                .dstStageMask = vk::PipelineStageFlagBits2::eFragmentShader,
                .dstAccessMask = vk::AccessFlagBits2::eShaderSampledRead,
                .oldLayout = vk::ImageLayout::eTransferDstOptimal,
                .newLayout = vk::ImageLayout::eShaderReadOnlyOptimal,
                .srcQueueFamilyIndex = vk::QueueFamilyIgnored,
                .dstQueueFamilyIndex = vk::QueueFamilyIgnored,
                .image = image_,
                .subresourceRange = range,
            };
            cmd.pipelineBarrier2({.imageMemoryBarrierCount = 1, .pImageMemoryBarriers = &to_shader});

            cmd.end();

            // submit, signal the timeline, wait on the CPU
            const std::uint64_t value = device_manager_->next_timeline_value();
            vk::CommandBufferSubmitInfo cmd_info{.commandBuffer = cmd};
            vk::SemaphoreSubmitInfo signal{
                .semaphore = device_manager_->get_timeline_semaphore(),
                .value = value,
                .stageMask = vk::PipelineStageFlagBits2::eAllCommands,
            };
            vk::SubmitInfo2 submit{
                .commandBufferInfoCount = 1,
                .pCommandBufferInfos = &cmd_info,
                .signalSemaphoreInfoCount = 1,
                .pSignalSemaphoreInfos = &signal,
            };
            const auto result = device_manager_->get_universal_queue().submit2(1, &submit, nullptr);
            if (result != vk::Result::eSuccess)
            {
                std::cerr << "Submit-2 failed\n";
            }
            device_manager_->wait_timeline(value);

            // GPU is done, so the pool and staging buffer can go
            device.destroyCommandPool(pool);
            // staging destroyed here
        }

        void Image::create()
        {
            vk::ImageCreateInfo create_info{
                .imageType = vk::ImageType::e2D,
                .format = creation_.format,
                .extent = {creation_.extent.width, creation_.extent.height, 1},
                .mipLevels = creation_.mip_levels,
                .arrayLayers = 1,
                .samples = creation_.samples,
                .tiling = vk::ImageTiling::eOptimal,
                .usage = creation_.usage,
                .sharingMode = vk::SharingMode::eExclusive,
                .initialLayout = vk::ImageLayout::eUndefined,
            };

            // TODO: for depth image use .flags = vma::AllocationCreateFlagBits::eDedicatedMemory
            vma::AllocationCreateInfo alloc_info{.usage = vma::MemoryUsage::eAutoPreferDevice};

            std::tie(allocation_, image_) = device_manager_->get_allocator().createImage(create_info, alloc_info);

            vk::ImageViewCreateInfo view_info{
                .image = image_,
                .viewType = vk::ImageViewType::e2D,
                .format = creation_.format,
                .subresourceRange = {creation_.aspect, 0, creation_.mip_levels, 0, 1},
            };
            view_ = device_manager_->get_device().createImageView(view_info);
        }

        void Image::destroy()
        {
            if (!image_)
            {
                return;
            }

            device_manager_->get_device().destroyImageView(view_);
            device_manager_->get_allocator().destroyImage(image_, allocation_);
            image_ = nullptr;
            allocation_ = nullptr;
            view_ = nullptr;
        }

        Sampler::Sampler(DeviceManager &device_manager, const SamplerCreationStruct &creation)
        {
            device_manager_ = &device_manager;
            creation_ = creation;

            create();
        }

        Sampler::~Sampler()
        {
            destroy();
        }

        Sampler::Sampler(Sampler &&other) noexcept : device_manager_(other.device_manager_),
                                                     creation_(other.creation_),
                                                     sampler_(other.sampler_)
        {
            other.sampler_ = nullptr;
        }

        Sampler &Sampler::operator=(Sampler &&other) noexcept
        {
            if (this != &other)
            {
                destroy();
                device_manager_ = other.device_manager_;
                creation_ = other.creation_;
                sampler_ = other.sampler_;
                other.sampler_ = nullptr;
            }
            return *this;
        }

        void Sampler::create()
        {
            const auto limits = device_manager_->get_physical_device().getProperties().limits;
            const bool anisotropy = creation_.max_anisotropy > 1.0f;
            const float max_aniso = std::min(creation_.max_anisotropy, limits.maxSamplerAnisotropy);

            vk::SamplerCreateInfo info{
                .magFilter = creation_.mag_filter,
                .minFilter = creation_.min_filter,
                .mipmapMode = creation_.mipmap_mode,
                .addressModeU = creation_.address_mode,
                .addressModeV = creation_.address_mode,
                .addressModeW = creation_.address_mode,
                .mipLodBias = 0.0f,
                .anisotropyEnable = anisotropy ? vk::True : vk::False,
                .maxAnisotropy = anisotropy ? max_aniso : 1.0f,
                .compareEnable = vk::False,
                .compareOp = vk::CompareOp::eAlways,
                .minLod = creation_.min_lod,
                .maxLod = creation_.max_lod,
                .borderColor = creation_.border_color,
                .unnormalizedCoordinates = vk::False,
            };

            sampler_ = device_manager_->get_device().createSampler(info);
            std::cout << "Sampler created\n";
        }

        void Sampler::destroy()
        {
            if (sampler_)
            {
                device_manager_->get_device().destroySampler(sampler_);
                sampler_ = nullptr;
                std::cout << "Sampler destroyed\n";
            }
        }

    } // namespace raii

    ImageData load_image_from_file(const char *file_path)
    {
        int width{0}, height{0}, channels{0};
        stbi_uc *data = stbi_load(file_path, &width, &height, &channels, STBI_rgb_alpha);

        if (!data)
        {
            std::cerr << "Failed to load image from file: " << file_path << '\n';
            return {};
        }

        ImageData result;
        result.width = width;
        result.height = height;
        result.pixels.assign(data, data + size_t(width) * height * 4);
        stbi_image_free(data); // freed here, so callers never touch stb
        std::cout << "Image loaded: " << file_path << '\n';

        return result;
    }
} // namespace kaju
