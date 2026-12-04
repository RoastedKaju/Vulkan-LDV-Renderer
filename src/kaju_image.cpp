#include <kaju_image.h>
#include <kaju_device_manager.h>
#include <kaju_buffer.h>

#include <stb_image.h>

#include <iostream>
#include <utility>
#include <bit>
#include <algorithm>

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

            // transitions a single mip level
            auto transition = [&](std::uint32_t level,
                                  vk::ImageLayout old_layout, vk::ImageLayout new_layout,
                                  vk::PipelineStageFlags2 src_stage, vk::AccessFlags2 src_access,
                                  vk::PipelineStageFlags2 dst_stage, vk::AccessFlags2 dst_access)
            {
                vk::ImageMemoryBarrier2 barrier{
                    .srcStageMask = src_stage,
                    .srcAccessMask = src_access,
                    .dstStageMask = dst_stage,
                    .dstAccessMask = dst_access,
                    .oldLayout = old_layout,
                    .newLayout = new_layout,
                    .srcQueueFamilyIndex = vk::QueueFamilyIgnored,
                    .dstQueueFamilyIndex = vk::QueueFamilyIgnored,
                    .image = image_,
                    .subresourceRange = {creation_.aspect, level, 1, 0, 1},
                };
                cmd.pipelineBarrier2({.imageMemoryBarrierCount = 1, .pImageMemoryBarriers = &barrier});
            };

            // undefined -> transfer dst (all mip levels at once)
            const vk::ImageSubresourceRange all_levels{creation_.aspect, 0, creation_.mip_levels, 0, 1};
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
                .subresourceRange = all_levels,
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

            // build the rest of the mip chain by blitting each level from the one above it
            std::int32_t mip_w = static_cast<std::int32_t>(creation_.extent.width);
            std::int32_t mip_h = static_cast<std::int32_t>(creation_.extent.height);

            for (std::uint32_t i = 1; i < creation_.mip_levels; ++i)
            {
                // level i-1 is complete, so it becomes the blit source
                transition(i - 1,
                           vk::ImageLayout::eTransferDstOptimal, vk::ImageLayout::eTransferSrcOptimal,
                           vk::PipelineStageFlagBits2::eTransfer, vk::AccessFlagBits2::eTransferWrite,
                           vk::PipelineStageFlagBits2::eTransfer, vk::AccessFlagBits2::eTransferRead);

                const std::int32_t next_w = std::max(mip_w / 2, 1);
                const std::int32_t next_h = std::max(mip_h / 2, 1);

                vk::ImageBlit blit{};
                blit.srcSubresource = vk::ImageSubresourceLayers{creation_.aspect, i - 1, 0, 1};
                blit.srcOffsets[1] = vk::Offset3D{mip_w, mip_h, 1};
                blit.dstSubresource = vk::ImageSubresourceLayers{creation_.aspect, i, 0, 1};
                blit.dstOffsets[1] = vk::Offset3D{next_w, next_h, 1};

                cmd.blitImage(image_, vk::ImageLayout::eTransferSrcOptimal,
                              image_, vk::ImageLayout::eTransferDstOptimal,
                              blit, vk::Filter::eLinear);

                // level i-1 is finished, so make it readable by shaders
                transition(i - 1,
                           vk::ImageLayout::eTransferSrcOptimal, vk::ImageLayout::eShaderReadOnlyOptimal,
                           vk::PipelineStageFlagBits2::eTransfer, vk::AccessFlagBits2::eTransferRead,
                           vk::PipelineStageFlagBits2::eFragmentShader, vk::AccessFlagBits2::eShaderSampledRead);

                mip_w = next_w;
                mip_h = next_h;
            }

            // the last level was only ever written to, never blitted from
            transition(creation_.mip_levels - 1,
                       vk::ImageLayout::eTransferDstOptimal, vk::ImageLayout::eShaderReadOnlyOptimal,
                       vk::PipelineStageFlagBits2::eTransfer, vk::AccessFlagBits2::eTransferWrite,
                       vk::PipelineStageFlagBits2::eFragmentShader, vk::AccessFlagBits2::eShaderSampledRead);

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
        result.mip_levels = calculate_mip_levels(result.width, result.height);
        result.pixels.assign(data, data + size_t(width) * height * 4);
        stbi_image_free(data); // freed here, so callers never touch stb
        std::cout << "Image loaded: " << file_path << '\n';

        return result;
    }

    std::uint32_t calculate_mip_levels(std::uint32_t width, std::uint32_t height)
    {
        return std::bit_width(std::max(width, height));
    }
} // namespace kaju
