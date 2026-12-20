#include "LDVcubemap.hpp"

#include <stb_image.h>
#include <glm/gtc/packing.hpp>

#include <filesystem>

#include "LDVcontext.hpp"
#include "LDVcommon.hpp"

namespace lets {
    HDRIData load_High_dynamic_range_image(const std::string &path) {
        if (!std::filesystem::exists(path)) {
            throw std::runtime_error("HDRI not found: " + path);
        }
        if (!stbi_is_hdr(path.c_str())) {
            throw std::runtime_error("Not a Radiance HDR file: " + path);
        }

        stbi_set_flip_vertically_on_load_thread(0);

        int width = 0, height = 0, channels = 0;
        const std::unique_ptr<float, decltype(&stbi_image_free)> pixels(stbi_loadf(path.c_str(), &width, &height, &channels, STBI_rgb_alpha), &stbi_image_free);
        if (!pixels) {
            throw std::runtime_error("could not load HDRI: " + path + " (" + stbi_failure_reason() + ")");
        }

        HDRIData data;
        data.width = static_cast<std::uint32_t>(width);
        data.height = static_cast<std::uint32_t>(height);

        const std::size_t pixel_count = std::size_t{data.width} * data.height;
        data.pixels.resize(pixel_count * 4);

        constexpr float half_max = 65504.0f;

        for (std::size_t i = 0; i < pixel_count; ++i) {
            const float *p = pixels.get() + i * 4;
            for (std::size_t c = 0; c < 4; ++c)
                data.pixels[i * 4 + c] = glm::packHalf1x16(std::min(p[c], half_max));
        }

        return data;
    }

    Image create_cubemap_from_hdri(Context *ctx, const HDRIData &hdri, std::uint32_t face_size, vk::ShaderModule shader, const std::uint32_t mip_count) {
        const auto device = ctx->get_device();

        // source panorama
        Image panorama{};
        const ImageDesc panorama_desc{
            .extent = {.width = hdri.width, .height = hdri.height},
            .format = vk::Format::eR16G16B16A16Sfloat,
            .usage = vk::ImageUsageFlagBits::eSampled | vk::ImageUsageFlagBits::eTransferDst,
        };
        panorama.create(ctx, panorama_desc);
        panorama.set_data(hdri.pixels.data(), hdri.size_bytes()); // ends in eShaderReadOnlyOptimal

        // destination cubemap
        Image cubemap{};
        ImageDesc cubemap_desc{
            .extent = {.width = face_size, .height = face_size},
            .format = vk::Format::eR16G16B16A16Sfloat,
            .usage = vk::ImageUsageFlagBits::eStorage | vk::ImageUsageFlagBits::eSampled,
            .mip_levels = mip_count,
            .array_layers = 6,
            .flags = vk::ImageCreateFlagBits::eCubeCompatible,
            .view_type = vk::ImageViewType::eCube,
        };
        cubemap.create(ctx, cubemap_desc);

        // storage writes need a 2D array view, cubemap.view() stays a cube view for sampling
        const vk::ImageViewCreateInfo storage_view_info{
            .image = cubemap.handle(),
            .viewType = vk::ImageViewType::e2DArray,
            .format = cubemap.format(),
            .subresourceRange = {
                .aspectMask = vk::ImageAspectFlagBits::eColor,
                .baseMipLevel = 0,
                .levelCount = 1,
                .baseArrayLayer = 0,
                .layerCount = 6,
            },
        };
        const vk::ImageView storage_view = device.createImageView(storage_view_info);

        // repeat around the horizon, clamp at the poles
        constexpr vk::SamplerCreateInfo sampler_info{
            .magFilter = vk::Filter::eLinear,
            .minFilter = vk::Filter::eLinear,
            .addressModeU = vk::SamplerAddressMode::eRepeat,
            .addressModeV = vk::SamplerAddressMode::eClampToEdge,
            .addressModeW = vk::SamplerAddressMode::eClampToEdge,
        };
        const vk::Sampler sampler = device.createSampler(sampler_info);

        // descriptors
        constexpr std::array bindings{
            vk::DescriptorSetLayoutBinding{
                .binding = 0,
                .descriptorType = vk::DescriptorType::eCombinedImageSampler,
                .descriptorCount = 1,
                .stageFlags = vk::ShaderStageFlagBits::eCompute,
            },
            vk::DescriptorSetLayoutBinding{
                .binding = 1,
                .descriptorType = vk::DescriptorType::eStorageImage,
                .descriptorCount = 1,
                .stageFlags = vk::ShaderStageFlagBits::eCompute,
            },
        };
        const vk::DescriptorSetLayoutCreateInfo set_layout_info{
            .bindingCount = static_cast<std::uint32_t>(bindings.size()),
            .pBindings = bindings.data(),
        };
        const vk::DescriptorSetLayout set_layout = device.createDescriptorSetLayout(set_layout_info);

        constexpr std::array pool_sizes{
            vk::DescriptorPoolSize{.type = vk::DescriptorType::eCombinedImageSampler, .descriptorCount = 1},
            vk::DescriptorPoolSize{.type = vk::DescriptorType::eStorageImage, .descriptorCount = 1},
        };
        const vk::DescriptorPoolCreateInfo pool_info{
            .maxSets = 1,
            .poolSizeCount = static_cast<std::uint32_t>(pool_sizes.size()),
            .pPoolSizes = pool_sizes.data(),
        };
        const vk::DescriptorPool pool = device.createDescriptorPool(pool_info);

        const vk::DescriptorSetAllocateInfo set_info{
            .descriptorPool = pool,
            .descriptorSetCount = 1,
            .pSetLayouts = &set_layout,
        };
        const vk::DescriptorSet set = device.allocateDescriptorSets(set_info).front();

        const vk::DescriptorImageInfo source_info{
            .sampler = sampler,
            .imageView = panorama.view(),
            .imageLayout = vk::ImageLayout::eShaderReadOnlyOptimal,
        };
        const vk::DescriptorImageInfo target_info{
            .imageView = storage_view,
            .imageLayout = vk::ImageLayout::eGeneral,
        };
        const std::array writes{
            vk::WriteDescriptorSet{
                .dstSet = set,
                .dstBinding = 0,
                .descriptorCount = 1,
                .descriptorType = vk::DescriptorType::eCombinedImageSampler,
                .pImageInfo = &source_info,
            },
            vk::WriteDescriptorSet{
                .dstSet = set,
                .dstBinding = 1,
                .descriptorCount = 1,
                .descriptorType = vk::DescriptorType::eStorageImage,
                .pImageInfo = &target_info,
            },
        };
        device.updateDescriptorSets(writes, {});

        // compute pipeline
        const vk::PipelineLayoutCreateInfo pipeline_layout_info{
            .setLayoutCount = 1,
            .pSetLayouts = &set_layout,
        };
        const vk::PipelineLayout pipeline_layout = device.createPipelineLayout(pipeline_layout_info);

        const vk::ComputePipelineCreateInfo pipeline_info{
            .stage = {
                .stage = vk::ShaderStageFlagBits::eCompute,
                .module = shader,
                .pName = "main",
            },
            .layout = pipeline_layout,
        };
        const vk::Pipeline pipeline = device.createComputePipeline(nullptr, pipeline_info).value;

        ctx->submit_immediate_cmd([&](const vk::CommandBuffer cmd) {
            using Stage = vk::PipelineStageFlagBits2;
            using Access = vk::AccessFlagBits2;

            // mip 0: undefined -> general for the compute write
            barrier_image_range(cmd, cubemap.handle(), 0, 1, 6,
                                vk::ImageLayout::eUndefined, vk::ImageLayout::eGeneral,
                                Stage::eNone, Access::eNone,
                                Stage::eComputeShader, Access::eShaderStorageWrite);

            cmd.bindPipeline(vk::PipelineBindPoint::eCompute, pipeline);
            cmd.bindDescriptorSets(vk::PipelineBindPoint::eCompute, pipeline_layout, 0, set, {});

            const std::uint32_t groups = (face_size + 7) / 8; // local_size is 8x8
            cmd.dispatch(groups, groups, 6);

            if (mip_count <= 1) {
                barrier_image_range(cmd, cubemap.handle(), 0, 1, 6,
                                    vk::ImageLayout::eGeneral, vk::ImageLayout::eShaderReadOnlyOptimal,
                                    Stage::eComputeShader, Access::eShaderStorageWrite,
                                    Stage::eAllCommands, Access::eShaderRead);
                return;
            }

            // mip 0 becomes the blit source, the rest are blit destinations
            barrier_image_range(cmd, cubemap.handle(), 0, 1, 6,
                                vk::ImageLayout::eGeneral, vk::ImageLayout::eTransferSrcOptimal,
                                Stage::eComputeShader, Access::eShaderStorageWrite,
                                Stage::eAllTransfer, Access::eTransferRead);
            barrier_image_range(cmd, cubemap.handle(), 1, mip_count - 1, 6,
                                vk::ImageLayout::eUndefined, vk::ImageLayout::eTransferDstOptimal,
                                Stage::eNone, Access::eNone,
                                Stage::eAllTransfer, Access::eTransferWrite);

            auto size = static_cast<std::int32_t>(face_size);

            for (std::uint32_t level = 1; level < mip_count; ++level) {
                const std::int32_t next = std::max(size / 2, 1);

                // all 6 faces in one blit
                vk::ImageBlit2 blit{
                    .srcSubresource = {.aspectMask = vk::ImageAspectFlagBits::eColor, .mipLevel = level - 1, .baseArrayLayer = 0, .layerCount = 6},
                    .dstSubresource = {.aspectMask = vk::ImageAspectFlagBits::eColor, .mipLevel = level, .baseArrayLayer = 0, .layerCount = 6},
                };
                blit.srcOffsets[1] = vk::Offset3D{.x = size, .y = size, .z = 1};
                blit.dstOffsets[1] = vk::Offset3D{.x = next, .y = next, .z = 1};

                const vk::BlitImageInfo2 blit_info{
                    .srcImage = cubemap.handle(),
                    .srcImageLayout = vk::ImageLayout::eTransferSrcOptimal,
                    .dstImage = cubemap.handle(),
                    .dstImageLayout = vk::ImageLayout::eTransferDstOptimal,
                    .regionCount = 1,
                    .pRegions = &blit,
                    .filter = vk::Filter::eLinear,
                };
                cmd.blitImage2(blit_info);

                // this level is the source of the next one
                barrier_image_range(cmd, cubemap.handle(), level, 1, 6,
                                    vk::ImageLayout::eTransferDstOptimal, vk::ImageLayout::eTransferSrcOptimal,
                                    Stage::eAllTransfer, Access::eTransferWrite,
                                    Stage::eAllTransfer, Access::eTransferRead);
                size = next;
            }

            // every level: transfer src -> shader read
            barrier_image_range(cmd, cubemap.handle(), 0, mip_count, 6,
                                vk::ImageLayout::eTransferSrcOptimal, vk::ImageLayout::eShaderReadOnlyOptimal,
                                Stage::eAllTransfer, Access::eTransferRead,
                                Stage::eAllCommands, Access::eShaderRead);
        });
        cubemap.set_layout(vk::ImageLayout::eShaderReadOnlyOptimal);

        // the submit has finished, so the temporaries can go
        device.destroyPipeline(pipeline);
        device.destroyPipelineLayout(pipeline_layout);
        device.destroyDescriptorPool(pool);
        device.destroyDescriptorSetLayout(set_layout);
        device.destroySampler(sampler);
        device.destroyImageView(storage_view);
        panorama.destroy();

        return cubemap;
    }
}
