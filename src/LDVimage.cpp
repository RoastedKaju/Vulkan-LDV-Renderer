#include "LDVimage.hpp"

#include <stb_image.h>
#include <vulkan/vulkan_format_traits.hpp>

#include <cassert>
#include <stdexcept>
#include <utility>
#include <filesystem>
#include <memory>

#include "LDVcommon.hpp"
#include "LDVbuffer.hpp"
#include "LDVcontext.hpp"

namespace lets {
    void Sampler::create(Context *ctx, const SamplerDesc &desc) {
        context_ = ctx;

        const float device_max_anisotropy = context_->get_physical_device().getProperties().limits.maxSamplerAnisotropy;

        const vk::SamplerCreateInfo info{
            .magFilter = desc.mag_filter,
            .minFilter = desc.min_filter,
            .mipmapMode = desc.mipmap_mode,
            .addressModeU = desc.address_mode,
            .addressModeV = desc.address_mode,
            .addressModeW = desc.address_mode,
            .mipLodBias = desc.lod_bias,
            .anisotropyEnable = desc.max_anisotropy > 1.0f,
            .maxAnisotropy = std::min(desc.max_anisotropy, device_max_anisotropy),
            .compareEnable = desc.compare_enable,
            .compareOp = desc.compare_op,
            .minLod = desc.min_lod,
            .maxLod = desc.max_lod,
            .borderColor = desc.border_color,
        };
        sampler_ = context_->get_device().createSampler(info);
    }

    void Sampler::destroy() {
        if (sampler_) {
            context_->get_device().destroySampler(sampler_);
            sampler_ = nullptr;
        }
    }

    Image::Image(Image &&other) noexcept {
        *this = std::move(other);
    }

    Image &Image::operator=(Image &&other) noexcept {
        if (this == &other) {
            return *this;
        }

        destroy();

        context_ = std::exchange(other.context_, nullptr);
        image_ = std::exchange(other.image_, nullptr);
        allocation_ = std::exchange(other.allocation_, nullptr);
        view_ = std::exchange(other.view_, nullptr);

        extent_ = std::exchange(other.extent_, {});
        format_ = std::exchange(other.format_, vk::Format::eUndefined);
        layout_ = std::exchange(other.layout_, vk::ImageLayout::eUndefined);
        mip_levels_ = std::exchange(other.mip_levels_, 1);
        aspect_ = std::exchange(other.aspect_, vk::ImageAspectFlagBits::eColor);
        samples_ = std::exchange(other.samples_, vk::SampleCountFlagBits::e1);

        return *this;
    }

    void Image::create(Context *ctx, const ImageDesc &desc) {
        assert(desc.extent.width > 0 && desc.extent.height > 0);
        assert(desc.mip_levels >= 1);

        context_ = ctx;
        extent_ = desc.extent;
        format_ = desc.format;
        mip_levels_ = desc.mip_levels;
        aspect_ = desc.aspect;
        layout_ = vk::ImageLayout::eUndefined;
        samples_ = desc.samples;
        array_layers_ = desc.array_layers;
        flags_ = desc.flags;
        view_type_ = desc.view_type;
        assert(samples_ == vk::SampleCountFlagBits::e1 || desc.mip_levels == 1);

        const auto device = context_->get_device();
        const auto allocator = context_->get_allocator();

        vk::ImageUsageFlags usage = desc.usage;
        if (mip_levels_ > 1) {
            usage |= vk::ImageUsageFlagBits::eTransferSrc | vk::ImageUsageFlagBits::eTransferDst;
        }

        const vk::ImageCreateInfo image_info{
            .flags = desc.flags,
            .imageType = vk::ImageType::e2D,
            .format = format_,
            .extent = {.width = extent_.width, .height = extent_.height, .depth = 1},
            .mipLevels = mip_levels_,
            .arrayLayers = desc.array_layers,
            .samples = samples_,
            .tiling = vk::ImageTiling::eOptimal,
            .usage = usage,
            .sharingMode = vk::SharingMode::eExclusive,
            .initialLayout = vk::ImageLayout::eUndefined,
        };
        constexpr vma::AllocationCreateInfo alloc_info{
            .usage = vma::MemoryUsage::eAutoPreferDevice,
        };

        const auto result = allocator.createImage(image_info, alloc_info);
        allocation_ = result.first;
        image_ = result.second;

        const vk::ImageViewCreateInfo view_info{
            .image = image_,
            .viewType = desc.view_type,
            .format = format_,
            .subresourceRange = {
                .aspectMask = aspect_,
                .baseMipLevel = 0,
                .levelCount = mip_levels_,
                .baseArrayLayer = 0,
                .layerCount = desc.array_layers,
            },
        };
        view_ = device.createImageView(view_info);

        static_cast<void>(allocator.getAllocationInfo2(allocation_));
    }

    void Image::destroy() {
        if (view_) {
            context_->get_device().destroyImageView(view_);
            view_ = nullptr;
        }
        if (image_) {
            context_->get_allocator().destroyImage(image_, allocation_);
            image_ = nullptr;
            allocation_ = nullptr;
        }

        context_ = nullptr;
        extent_ = {};
        format_ = vk::Format::eUndefined;
        layout_ = vk::ImageLayout::eUndefined;
        mip_levels_ = 1;
        aspect_ = vk::ImageAspectFlagBits::eColor;
        samples_ = vk::SampleCountFlagBits::e1;
    }

    void Image::set_data(const void *data, const vk::DeviceSize size) {
        assert(size == static_cast<vk::DeviceSize>(extent_.width) * extent_.height * vk::blockSize(format_) && "expects tightly packed pixels");
        assert(samples_ == vk::SampleCountFlagBits::e1);

        if (mip_levels_ > 1) {
            constexpr auto required = vk::FormatFeatureFlagBits::eBlitSrc |
                                      vk::FormatFeatureFlagBits::eBlitDst |
                                      vk::FormatFeatureFlagBits::eSampledImageFilterLinear;
            const auto props = context_->get_physical_device().getFormatProperties(format_);
            assert((props.optimalTilingFeatures & required) == required && "format can't generate mips with blits");
        }

        // staging buffer
        Buffer staging{};
        staging.create(context_, {
                           .size = size,
                           .usage = vk::BufferUsageFlagBits::eTransferSrc,
                           .memory = MemoryType::Upload,
                       });
        staging.set_data(data, size);

        context_->submit_immediate_cmd([&](const vk::CommandBuffer cmd) {
            // every mip, undefined -> transfer dst
            image_barrier(cmd, image_, aspect_, 0, mip_levels_,
                          vk::ImageLayout::eUndefined, vk::ImageLayout::eTransferDstOptimal,
                          vk::PipelineStageFlagBits2::eNone, vk::AccessFlagBits2::eNone,
                          vk::PipelineStageFlagBits2::eAllTransfer, vk::AccessFlagBits2::eTransferWrite);

            // buffer -> mip 0
            const vk::BufferImageCopy region{
                .bufferOffset = 0,
                .bufferRowLength = 0, // tightly packed
                .bufferImageHeight = 0,
                .imageSubresource = {
                    .aspectMask = aspect_,
                    .mipLevel = 0,
                    .baseArrayLayer = 0,
                    .layerCount = 1,
                },
                .imageExtent = {.width = extent_.width, .height = extent_.height, .depth = 1},
            };
            cmd.copyBufferToImage(staging.handle(), image_, vk::ImageLayout::eTransferDstOptimal, region);

            auto mip_w = static_cast<std::int32_t>(extent_.width);
            auto mip_h = static_cast<std::int32_t>(extent_.height);

            for (std::uint32_t i = 1; i < mip_levels_; ++i) {
                // previous mip, transfer dst -> transfer src
                image_barrier(cmd, image_, aspect_, i - 1, 1,
                              vk::ImageLayout::eTransferDstOptimal, vk::ImageLayout::eTransferSrcOptimal,
                              vk::PipelineStageFlagBits2::eAllTransfer, vk::AccessFlagBits2::eTransferWrite,
                              vk::PipelineStageFlagBits2::eAllTransfer, vk::AccessFlagBits2::eTransferRead);

                const std::int32_t next_w = std::max(mip_w / 2, 1);
                const std::int32_t next_h = std::max(mip_h / 2, 1);

                vk::ImageBlit2 blit{
                    .srcSubresource = {.aspectMask = aspect_, .mipLevel = i - 1, .baseArrayLayer = 0, .layerCount = 1},
                    .dstSubresource = {.aspectMask = aspect_, .mipLevel = i, .baseArrayLayer = 0, .layerCount = 1},
                };
                blit.srcOffsets[1] = vk::Offset3D{.x = mip_w, .y = mip_h, .z = 1};
                blit.dstOffsets[1] = vk::Offset3D{.x = next_w, .y = next_h, .z = 1};

                const vk::BlitImageInfo2 blit_info{
                    .srcImage = image_,
                    .srcImageLayout = vk::ImageLayout::eTransferSrcOptimal,
                    .dstImage = image_,
                    .dstImageLayout = vk::ImageLayout::eTransferDstOptimal,
                    .regionCount = 1,
                    .pRegions = &blit,
                    .filter = vk::Filter::eLinear,
                };
                cmd.blitImage2(blit_info);

                // previous mip is finished: transfer src -> shader read
                image_barrier(cmd, image_, aspect_, i - 1, 1,
                              vk::ImageLayout::eTransferSrcOptimal, vk::ImageLayout::eShaderReadOnlyOptimal,
                              vk::PipelineStageFlagBits2::eAllTransfer, vk::AccessFlagBits2::eTransferRead,
                              vk::PipelineStageFlagBits2::eAllCommands, vk::AccessFlagBits2::eShaderRead);

                mip_w = next_w;
                mip_h = next_h;
            }

            // the last mip
            image_barrier(cmd, image_, aspect_, mip_levels_ - 1, 1,
                          vk::ImageLayout::eTransferDstOptimal, vk::ImageLayout::eShaderReadOnlyOptimal,
                          vk::PipelineStageFlagBits2::eAllTransfer, vk::AccessFlagBits2::eTransferWrite,
                          vk::PipelineStageFlagBits2::eAllCommands, vk::AccessFlagBits2::eShaderRead);
        });

        layout_ = vk::ImageLayout::eShaderReadOnlyOptimal;

        staging.destroy();
    }

    void RenderTarget::create(Context *ctx, const RenderTargetDesc &desc) {
        assert(!(desc.swapchain && !desc.color_formats.empty()) && "swapchain or owned colors, not both");
        assert(desc.color_formats.size() <= max_colors);
        context_ = ctx;
        desc_ = desc;
        extent_ = {};

        // reserve one bindless slot per owned color image, they stay empty until the images exist
        auto &table = context_->get_descriptor_manager();
        for (std::size_t i = 0; i < desc.color_formats.size(); ++i) {
            color_indices_.push_back(table.reserve_texture());
        }

        if (!follows_swapchain()) {
            resize(desc.extent); // fixed size, create right away
        }
    }

    void RenderTarget::destroy() {
        destroy_images();

        auto &table = context_->get_descriptor_manager();
        for (const std::uint32_t index: color_indices_) {
            table.remove_texture(index);
        }
        color_indices_.clear();
        extent_ = vk::Extent2D{};
    }

    void RenderTarget::resize(const vk::Extent2D extent) {
        if (extent == extent_) {
            return;
        }
        if (!colors_.empty() || !msaa_colors_.empty() || depth_.handle()) {
            context_->get_device().waitIdle();
            destroy_images();
        }
        create_images(extent);
        extent_ = extent;
    }

    /**
     * Since swapchain has empty color formats list, MSAA won't really make sense for rendering directly into swapchain
     */
    void RenderTarget::create_images(const vk::Extent2D extent) {
        const auto &table = context_->get_descriptor_manager();

        const bool is_multisampled = desc_.samples != vk::SampleCountFlagBits::e1;

        for (std::size_t i = 0; i < desc_.color_formats.size(); ++i) {
            const auto format = desc_.color_formats[i];

            // single-sample image.
            Image color{};
            ImageDesc color_desc{
                .extent = extent,
                .format = format,
                .usage = vk::ImageUsageFlagBits::eColorAttachment | vk::ImageUsageFlagBits::eSampled,
                .samples = vk::SampleCountFlagBits::e1,
            };
            color.create(context_, color_desc);
            table.update_texture(color_indices_[i], color.view());
            colors_.push_back(std::move(color));

            // multisampled rendering attachment
            if (is_multisampled) {
                Image msaa_color{};

                ImageDesc msaa_desc{
                    .extent = extent,
                    .format = format,
                    .usage = vk::ImageUsageFlagBits::eColorAttachment | vk::ImageUsageFlagBits::eTransientAttachment,
                    .samples = desc_.samples,
                };
                msaa_color.create(context_, msaa_desc);
                msaa_colors_.push_back(std::move(msaa_color));
            }
        }

        if (has_depth()) {
            const ImageDesc depth_desc{
                .extent = extent,
                .format = desc_.depth_format,
                .usage = vk::ImageUsageFlagBits::eDepthStencilAttachment,
                .aspect = vk::ImageAspectFlagBits::eDepth,
                .samples = desc_.samples,
            };
            depth_.create(context_, depth_desc);
        }
    }

    void RenderTarget::destroy_images() {
        for (Image &image: msaa_colors_) {
            image.destroy();
        }
        msaa_colors_.clear();

        for (Image &image: colors_) {
            image.destroy();
        }
        colors_.clear();
        depth_.destroy();
    }

    void DefaultImages::create(Context *ctx) {
        context_ = ctx;

        make(white_srgb_, vk::Format::eR8G8B8A8Srgb, {255, 255, 255, 255});
        make(black_srgb_, vk::Format::eR8G8B8A8Srgb, {0, 0, 0, 255});
        make(white_linear_, vk::Format::eR8G8B8A8Unorm, {255, 255, 255, 255});
        make(flat_normal_, vk::Format::eR8G8B8A8Unorm, {128, 128, 255, 255});
    }

    void DefaultImages::destroy() {
        if (!context_) {
            return;
        }

        release(white_srgb_);
        release(black_srgb_);
        release(white_linear_);
        release(flat_normal_);
        context_ = nullptr;
    }

    void DefaultImages::make(Entry &entry, const vk::Format format, const std::array<std::uint8_t, 4> &rgba) const {
        const ImageDesc desc{
            .extent = {.width = 1, .height = 1},
            .format = format,
            .usage = vk::ImageUsageFlagBits::eSampled | vk::ImageUsageFlagBits::eTransferDst,
        };
        entry.image.create(context_, desc);
        entry.image.set_data(rgba.data(), rgba.size());
        entry.index = context_->get_descriptor_manager().add_texture(entry.image.view());
    }

    void DefaultImages::release(Entry &entry) const {
        context_->get_descriptor_manager().remove_texture(entry.index);
        entry.image.destroy();
    }

    ImageData load_image(const std::string &path) {
        int width = 0;
        int height = 0;
        int channels = 0;
        stbi_uc *pixels = stbi_load(path.c_str(), &width, &height, &channels, STBI_rgb_alpha);
        if (!pixels) {
            throw std::runtime_error("could not load image: " + path + " (" + stbi_failure_reason() + ")");
        }

        ImageData data;
        data.width = static_cast<std::uint32_t>(width);
        data.height = static_cast<std::uint32_t>(height);
        data.pixels.assign(pixels, pixels + static_cast<std::size_t>(width) * height * 4);

        stbi_image_free(pixels);
        return data;
    }
}
