#include "LDVibl.hpp"

#include <array>
#include <vector>

#include <LDVcontext.hpp>
#include <LDVcommon.hpp>

namespace lets {
    namespace {
        constexpr std::uint32_t irradiance_size = 32;
        constexpr std::uint32_t irradiance_samples = 512;
        constexpr std::uint32_t prefilter_size = 256;
        constexpr std::uint32_t prefilter_mips = 7; // 256 down to 4
        constexpr std::uint32_t prefilter_samples = 512;
        constexpr std::uint32_t brdf_size = 256;

        /**
         *  matches the push constants irradiance and prefilter shaders
         */
        struct FilterPush {
            float roughness;
            std::uint32_t sample_count;
            std::uint32_t env_size;
            std::uint32_t padding;
        };

        ImageDesc cube_desc(const std::uint32_t size, const std::uint32_t mips) {
            return ImageDesc{
                .extent = {.width = size, .height = size},
                .format = vk::Format::eR16G16B16A16Sfloat,
                .usage = vk::ImageUsageFlagBits::eStorage | vk::ImageUsageFlagBits::eSampled,
                .mip_levels = mips,
                .array_layers = 6,
                .flags = vk::ImageCreateFlagBits::eCubeCompatible,
                .view_type = vk::ImageViewType::eCube,
            };
        }

        vk::ImageView make_view(const vk::Device device, const vk::Image image, const vk::ImageViewType type, const std::uint32_t base_mip, const std::uint32_t layers) {
            const vk::ImageViewCreateInfo info{
                .image = image,
                .viewType = type,
                .format = vk::Format::eR16G16B16A16Sfloat,
                .subresourceRange = {
                    .aspectMask = vk::ImageAspectFlagBits::eColor,
                    .baseMipLevel = base_mip,
                    .levelCount = 1,
                    .baseArrayLayer = 0,
                    .layerCount = layers,
                },
            };
            return device.createImageView(info);
        }

        vk::Pipeline make_compute_pipeline(const vk::Device device, const vk::ShaderModule module, const vk::PipelineLayout layout) {
            const vk::ComputePipelineCreateInfo info{
                .stage = {
                    .stage = vk::ShaderStageFlagBits::eCompute,
                    .module = module,
                    .pName = "main",
                },
                .layout = layout,
            };
            return device.createComputePipeline(nullptr, info).value;
        }
    }

    void IBLEnvironment::create(Context *ctx, const Image &environment, std::uint32_t environment_size, const IBLShaders &shaders) {
        context_ = ctx;
        const auto device = context_->get_device();

        // output images
        irradiance_.create(ctx, cube_desc(irradiance_size, 1));
        prefiltered_.create(ctx, cube_desc(prefilter_size, prefilter_mips));

        constexpr ImageDesc lut_desc{
            .extent = {.width = brdf_size, .height = brdf_size},
            .format = vk::Format::eR16G16B16A16Sfloat, // RGBA16F storage is guaranteed, RG16F is not
            .usage = vk::ImageUsageFlagBits::eStorage | vk::ImageUsageFlagBits::eSampled,
        };
        brdf_lut_.create(ctx, lut_desc);

        // one sampler for the generation passes and for rendering
        constexpr vk::SamplerCreateInfo sampler_info{
            .magFilter = vk::Filter::eLinear,
            .minFilter = vk::Filter::eLinear,
            .mipmapMode = vk::SamplerMipmapMode::eLinear,
            .addressModeU = vk::SamplerAddressMode::eClampToEdge,
            .addressModeV = vk::SamplerAddressMode::eClampToEdge,
            .addressModeW = vk::SamplerAddressMode::eClampToEdge,
            .minLod = 0.0f,
            .maxLod = VK_LOD_CLAMP_NONE,
        };
        sampler_ = device.createSampler(sampler_info);

        // temporary compute objects
        constexpr std::array filter_bindings{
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

        constexpr std::array lut_bindings{
            vk::DescriptorSetLayoutBinding{
                .binding = 0,
                .descriptorType = vk::DescriptorType::eStorageImage,
                .descriptorCount = 1,
                .stageFlags = vk::ShaderStageFlagBits::eCompute,
            },
        };

        const vk::DescriptorSetLayoutCreateInfo filter_layout_info{
            .bindingCount = static_cast<std::uint32_t>(filter_bindings.size()),
            .pBindings = filter_bindings.data(),
        };
        const vk::DescriptorSetLayoutCreateInfo lut_layout_info{
            .bindingCount = static_cast<std::uint32_t>(lut_bindings.size()),
            .pBindings = lut_bindings.data(),
        };

        const vk::DescriptorSetLayout filter_layout = device.createDescriptorSetLayout(filter_layout_info);

        const vk::DescriptorSetLayout lut_layout = device.createDescriptorSetLayout(lut_layout_info);

        constexpr vk::PushConstantRange push_range{
            .stageFlags = vk::ShaderStageFlagBits::eCompute,
            .offset = 0,
            .size = sizeof(FilterPush),
        };
        const vk::PipelineLayoutCreateInfo filter_pipeline_layout_info{
            .setLayoutCount = 1,
            .pSetLayouts = &filter_layout,
            .pushConstantRangeCount = 1,
            .pPushConstantRanges = &push_range,
        };

        const vk::PipelineLayoutCreateInfo lut_pipeline_layout_info{
            .setLayoutCount = 1,
            .pSetLayouts = &lut_layout,
        };

        const vk::PipelineLayout filter_pipeline_layout = device.createPipelineLayout(filter_pipeline_layout_info);
        const vk::PipelineLayout lut_pipeline_layout = device.createPipelineLayout(lut_pipeline_layout_info);

        const vk::Pipeline irradiance_pipeline = make_compute_pipeline(device, shaders.irradiance, filter_pipeline_layout);
        const vk::Pipeline prefilter_pipeline = make_compute_pipeline(device, shaders.prefilter, filter_pipeline_layout);
        const vk::Pipeline lut_pipeline = make_compute_pipeline(device, shaders.brdf_lut, lut_pipeline_layout);

        // sets: [0] irradiance, [1 .. prefilter_mips] one per prefilter mip, [last] brdf lut
        constexpr std::uint32_t filter_set_count = 1 + prefilter_mips;
        constexpr std::array pool_sizes{
            vk::DescriptorPoolSize{.type = vk::DescriptorType::eCombinedImageSampler, .descriptorCount = filter_set_count},
            vk::DescriptorPoolSize{.type = vk::DescriptorType::eStorageImage, .descriptorCount = filter_set_count + 1},
        };

        const vk::DescriptorPoolCreateInfo compute_pool_info{
            .maxSets = filter_set_count + 1,
            .poolSizeCount = static_cast<std::uint32_t>(pool_sizes.size()),
            .pPoolSizes = pool_sizes.data(),
        };
        const vk::DescriptorPool compute_pool = device.createDescriptorPool(compute_pool_info);

        std::vector set_layouts(filter_set_count, filter_layout);
        set_layouts.push_back(lut_layout);
        const vk::DescriptorSetAllocateInfo compute_set_info{
            .descriptorPool = compute_pool,
            .descriptorSetCount = static_cast<std::uint32_t>(set_layouts.size()),
            .pSetLayouts = set_layouts.data(),
        };
        const std::vector<vk::DescriptorSet> sets = device.allocateDescriptorSets(compute_set_info);

        // storage views
        const vk::ImageView irradiance_view = make_view(device, irradiance_.handle(), vk::ImageViewType::e2DArray, 0, 6);
        std::vector<vk::ImageView> prefilter_views;
        prefilter_views.reserve(prefilter_mips);
        for (std::uint32_t mip = 0; mip < prefilter_mips; ++mip) {
            prefilter_views.push_back(make_view(device, prefiltered_.handle(), vk::ImageViewType::e2DArray, mip, 6));
        }
        const vk::ImageView lut_view = make_view(device, brdf_lut_.handle(), vk::ImageViewType::e2D, 0, 1);

        // descriptor writes
        const vk::DescriptorImageInfo env_info{
            .sampler = sampler_,
            .imageView = environment.view(),
            .imageLayout = vk::ImageLayout::eShaderReadOnlyOptimal,
        };

        std::vector<vk::DescriptorImageInfo> storage_infos;
        storage_infos.reserve(filter_set_count + 1);

        storage_infos.push_back({.imageView = irradiance_view, .imageLayout = vk::ImageLayout::eGeneral});

        for (const vk::ImageView view: prefilter_views) {
            storage_infos.push_back({.imageView = view, .imageLayout = vk::ImageLayout::eGeneral});
        }

        storage_infos.push_back({.imageView = lut_view, .imageLayout = vk::ImageLayout::eGeneral});

        std::vector<vk::WriteDescriptorSet> writes;
        for (std::uint32_t i = 0; i < filter_set_count; ++i) {
            writes.push_back({
                .dstSet = sets[i],
                .dstBinding = 0,
                .descriptorCount = 1,
                .descriptorType = vk::DescriptorType::eCombinedImageSampler,
                .pImageInfo = &env_info,
            });
            writes.push_back({
                .dstSet = sets[i],
                .dstBinding = 1,
                .descriptorCount = 1,
                .descriptorType = vk::DescriptorType::eStorageImage,
                .pImageInfo = &storage_infos[i],
            });
        }

        writes.push_back({
            .dstSet = sets[filter_set_count],
            .dstBinding = 0,
            .descriptorCount = 1,
            .descriptorType = vk::DescriptorType::eStorageImage,
            .pImageInfo = &storage_infos[filter_set_count],
        });
        device.updateDescriptorSets(writes, {});

        // generate everything in one submit
        context_->submit_immediate_cmd([&](const vk::CommandBuffer cmd) {
            using Stage = vk::PipelineStageFlagBits2;
            using Access = vk::AccessFlagBits2;

            const auto to_general = [&](const Image &image, const std::uint32_t mips, const std::uint32_t layers) {
                barrier_image_range(cmd, image.handle(), 0, mips, layers,
                                    vk::ImageLayout::eUndefined, vk::ImageLayout::eGeneral,
                                    Stage::eNone, Access::eNone,
                                    Stage::eComputeShader, Access::eShaderStorageWrite);
            };
            to_general(irradiance_, 1, 6);
            to_general(prefiltered_, prefilter_mips, 6);
            to_general(brdf_lut_, 1, 1);

            // irradiance
            cmd.bindPipeline(vk::PipelineBindPoint::eCompute, irradiance_pipeline);
            cmd.bindDescriptorSets(vk::PipelineBindPoint::eCompute, filter_pipeline_layout, 0, sets[0], {});

            const FilterPush irradiance_push{
                .roughness = 0.0f,
                .sample_count = irradiance_samples,
                .env_size = environment_size,
                .padding = 0,
            };

            cmd.pushConstants<FilterPush>(filter_pipeline_layout, vk::ShaderStageFlagBits::eCompute, 0, irradiance_push);
            cmd.dispatch((irradiance_size + 7) / 8, (irradiance_size + 7) / 8, 6);

            // prefiltered specular, one dispatch per mip, roughness grows with the mip
            cmd.bindPipeline(vk::PipelineBindPoint::eCompute, prefilter_pipeline);
            for (std::uint32_t mip = 0; mip < prefilter_mips; ++mip) {
                cmd.bindDescriptorSets(vk::PipelineBindPoint::eCompute, filter_pipeline_layout, 0, sets[1 + mip], {});
                const FilterPush push{
                    .roughness = static_cast<float>(mip) / static_cast<float>(prefilter_mips - 1),
                    .sample_count = prefilter_samples,
                    .env_size = environment_size,
                    .padding = 0,
                };
                cmd.pushConstants<FilterPush>(filter_pipeline_layout, vk::ShaderStageFlagBits::eCompute, 0, push);
                const std::uint32_t mip_size = std::max(prefilter_size >> mip, 1u);
                cmd.dispatch((mip_size + 7) / 8, (mip_size + 7) / 8, 6);
            }

            // brdf lut
            cmd.bindPipeline(vk::PipelineBindPoint::eCompute, lut_pipeline);
            cmd.bindDescriptorSets(vk::PipelineBindPoint::eCompute, lut_pipeline_layout, 0, sets[filter_set_count], {});
            cmd.dispatch((brdf_size + 7) / 8, (brdf_size + 7) / 8, 1);

            // everything -> shader read
            const auto to_read = [&](const Image &image, const std::uint32_t mips, const std::uint32_t layers) {
                barrier_image_range(cmd, image.handle(), 0, mips, layers,
                                    vk::ImageLayout::eGeneral, vk::ImageLayout::eShaderReadOnlyOptimal,
                                    Stage::eComputeShader, Access::eShaderStorageWrite,
                                    Stage::eAllCommands, Access::eShaderRead);
            };
            to_read(irradiance_, 1, 6);
            to_read(prefiltered_, prefilter_mips, 6);
            to_read(brdf_lut_, 1, 1);
        });

        irradiance_.set_layout(vk::ImageLayout::eShaderReadOnlyOptimal);
        prefiltered_.set_layout(vk::ImageLayout::eShaderReadOnlyOptimal);
        brdf_lut_.set_layout(vk::ImageLayout::eShaderReadOnlyOptimal);

        // the submit has finished, drop the temporaries
        device.destroyImageView(lut_view);
        for (const vk::ImageView view: prefilter_views) {
            device.destroyImageView(view);
        }
        device.destroyImageView(irradiance_view);
        device.destroyDescriptorPool(compute_pool);
        device.destroyPipeline(lut_pipeline);
        device.destroyPipeline(prefilter_pipeline);
        device.destroyPipeline(irradiance_pipeline);
        device.destroyPipelineLayout(lut_pipeline_layout);
        device.destroyPipelineLayout(filter_pipeline_layout);
        device.destroyDescriptorSetLayout(lut_layout);
        device.destroyDescriptorSetLayout(filter_layout);

        // the set that pipelines bind while rendering
        constexpr std::array render_bindings{
            vk::DescriptorSetLayoutBinding{
                .binding = 0,
                .descriptorType = vk::DescriptorType::eCombinedImageSampler,
                .descriptorCount = 1,
                .stageFlags = vk::ShaderStageFlagBits::eFragment,
            },
            vk::DescriptorSetLayoutBinding{
                .binding = 1,
                .descriptorType = vk::DescriptorType::eCombinedImageSampler,
                .descriptorCount = 1,
                .stageFlags = vk::ShaderStageFlagBits::eFragment,
            },
            vk::DescriptorSetLayoutBinding{
                .binding = 2,
                .descriptorType = vk::DescriptorType::eCombinedImageSampler,
                .descriptorCount = 1,
                .stageFlags = vk::ShaderStageFlagBits::eFragment,
            },
        };

        const vk::DescriptorSetLayoutCreateInfo render_layout_info{
            .bindingCount = static_cast<std::uint32_t>(render_bindings.size()),
            .pBindings = render_bindings.data(),
        };
        layout_ = device.createDescriptorSetLayout(render_layout_info);

        constexpr vk::DescriptorPoolSize render_pool_size{
            .type = vk::DescriptorType::eCombinedImageSampler,
            .descriptorCount = 3,
        };
        const vk::DescriptorPoolCreateInfo render_pool_info{
            .maxSets = 1,
            .poolSizeCount = 1,
            .pPoolSizes = &render_pool_size,
        };
        pool_ = device.createDescriptorPool(render_pool_info);

        const vk::DescriptorSetAllocateInfo render_set_info{
            .descriptorPool = pool_,
            .descriptorSetCount = 1,
            .pSetLayouts = &layout_,
        };
        set_ = device.allocateDescriptorSets(render_set_info).front();

        const std::array render_infos{
            vk::DescriptorImageInfo{.sampler = sampler_, .imageView = irradiance_.view(), .imageLayout = vk::ImageLayout::eShaderReadOnlyOptimal},
            vk::DescriptorImageInfo{.sampler = sampler_, .imageView = prefiltered_.view(), .imageLayout = vk::ImageLayout::eShaderReadOnlyOptimal},
            vk::DescriptorImageInfo{.sampler = sampler_, .imageView = brdf_lut_.view(), .imageLayout = vk::ImageLayout::eShaderReadOnlyOptimal},
        };
        std::array<vk::WriteDescriptorSet, 3> render_writes{};
        for (std::uint32_t i = 0; i < 3; ++i) {
            render_writes[i] = vk::WriteDescriptorSet{
                .dstSet = set_,
                .dstBinding = i,
                .descriptorCount = 1,
                .descriptorType = vk::DescriptorType::eCombinedImageSampler,
                .pImageInfo = &render_infos[i],
            };
        }
        device.updateDescriptorSets(render_writes, {});
    }

    void IBLEnvironment::destroy() {
        if (!context_) {
            return;
        }

        const auto device = context_->get_device();
        device.destroyDescriptorPool(pool_);
        device.destroyDescriptorSetLayout(layout_);
        device.destroySampler(sampler_);
        brdf_lut_.destroy();
        prefiltered_.destroy();
        irradiance_.destroy();

        pool_ = nullptr;
        layout_ = nullptr;
        sampler_ = nullptr;
        set_ = nullptr;
        context_ = nullptr;
    }

    float IBLEnvironment::prefilter_max_lod() {
        return static_cast<float>(prefilter_mips - 1);
    }
}
