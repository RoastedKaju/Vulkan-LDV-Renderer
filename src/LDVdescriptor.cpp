#include "LDVdescriptor.hpp"

#include <array>
#include <cassert>

#include "LDVcontext.hpp"

namespace lets {
    namespace {
        // reuse a freed slot if there is one, otherwise hand out the next fresh one
        std::uint32_t allocate_index(std::vector<std::uint32_t> &free_list, std::uint32_t &next, const std::uint32_t max) {
            if (!free_list.empty()) {
                const std::uint32_t index = free_list.back();
                free_list.pop_back();
                return index;
            }
            assert(next < max && "bindless table is full");
            return next++;
        }
    }

    void Descriptor::create(Context *ctx) {
        context_ = ctx;
        const auto device = context_->get_device();

        // pool, update-after-bind, room for exactly one set
        constexpr std::array pool_sizes{
            vk::DescriptorPoolSize{.type = vk::DescriptorType::eSampledImage, .descriptorCount = max_textures},
            vk::DescriptorPoolSize{.type = vk::DescriptorType::eSampler, .descriptorCount = max_samplers},
        };
        const vk::DescriptorPoolCreateInfo pool_info{
            .flags = vk::DescriptorPoolCreateFlagBits::eUpdateAfterBind,
            .maxSets = 1,
            .poolSizeCount = static_cast<std::uint32_t>(pool_sizes.size()),
            .pPoolSizes = pool_sizes.data(),
        };
        bindless_pool_ = device.createDescriptorPool(pool_info);

        // layout
        constexpr std::array bindings{
            vk::DescriptorSetLayoutBinding{
                .binding = 0,
                .descriptorType = vk::DescriptorType::eSampledImage,
                .descriptorCount = max_textures,
                .stageFlags = vk::ShaderStageFlagBits::eAll,
            },
            vk::DescriptorSetLayoutBinding{
                .binding = 1,
                .descriptorType = vk::DescriptorType::eSampler,
                .descriptorCount = max_samplers,
                .stageFlags = vk::ShaderStageFlagBits::eAll,
            },
        };

        // slots may stay empty, and can be written while the set is bound or in use
        constexpr auto flags = vk::DescriptorBindingFlagBits::ePartiallyBound |
                               vk::DescriptorBindingFlagBits::eUpdateAfterBind |
                               vk::DescriptorBindingFlagBits::eUpdateUnusedWhilePending;
        constexpr std::array binding_flags{flags, flags};

        const vk::DescriptorSetLayoutBindingFlagsCreateInfo flags_info{
            .bindingCount = static_cast<std::uint32_t>(binding_flags.size()),
            .pBindingFlags = binding_flags.data(),
        };
        const vk::DescriptorSetLayoutCreateInfo layout_info{
            .pNext = &flags_info,
            .flags = vk::DescriptorSetLayoutCreateFlagBits::eUpdateAfterBindPool,
            .bindingCount = static_cast<std::uint32_t>(bindings.size()),
            .pBindings = bindings.data(),
        };
        bindless_layout_ = device.createDescriptorSetLayout(layout_info);

        // global set
        const vk::DescriptorSetAllocateInfo alloc_info{
            .descriptorPool = bindless_pool_,
            .descriptorSetCount = 1,
            .pSetLayouts = &bindless_layout_,
        };
        bindless_set_ = device.allocateDescriptorSets(alloc_info).front();
    }

    void Descriptor::destroy() {
        const auto device = context_->get_device();
        if (bindless_pool_) {
            device.destroyDescriptorPool(bindless_pool_); // also frees the set
            bindless_pool_ = nullptr;
            bindless_set_ = nullptr;
        }
        if (bindless_layout_) {
            device.destroyDescriptorSetLayout(bindless_layout_);
            bindless_layout_ = nullptr;
        }
        free_textures_.clear();
        free_samplers_.clear();
        next_texture_ = 0;
        next_sampler_ = 0;
    }

    std::uint32_t Descriptor::add_texture(const vk::ImageView view) {
        const std::uint32_t index = reserve_texture();
        update_texture(index, view);
        return index;
    }

    std::uint32_t Descriptor::reserve_texture() {
        return allocate_index(free_textures_, next_texture_, max_textures);
    }

    void Descriptor::update_texture(const std::uint32_t index, const vk::ImageView view) const {
        assert(index < next_texture_);
        const vk::DescriptorImageInfo info{
            .imageView = view,
            .imageLayout = vk::ImageLayout::eShaderReadOnlyOptimal,
        };
        const vk::WriteDescriptorSet write{
            .dstSet = bindless_set_,
            .dstBinding = 0,
            .dstArrayElement = index,
            .descriptorCount = 1,
            .descriptorType = vk::DescriptorType::eSampledImage,
            .pImageInfo = &info,
        };
        context_->get_device().updateDescriptorSets(write, {});
    }

    void Descriptor::remove_texture(const std::uint32_t index) {
        assert(index < next_texture_);
        free_textures_.push_back(index);
    }

    std::uint32_t Descriptor::add_sampler(const vk::Sampler sampler) {
        const std::uint32_t index = allocate_index(free_samplers_, next_sampler_, max_samplers);

        const vk::DescriptorImageInfo info{.sampler = sampler};
        const vk::WriteDescriptorSet write{
            .dstSet = bindless_set_,
            .dstBinding = 1,
            .dstArrayElement = index,
            .descriptorCount = 1,
            .descriptorType = vk::DescriptorType::eSampler,
            .pImageInfo = &info,
        };
        context_->get_device().updateDescriptorSets(write, {});
        return index;
    }

    void Descriptor::remove_sampler(const std::uint32_t index) {
        assert(index < next_sampler_);
        free_samplers_.push_back(index);
    }

    void Descriptor::bind(const vk::CommandBuffer cmd, const vk::PipelineLayout layout, const vk::PipelineBindPoint bind_point) const {
        cmd.bindDescriptorSets(bind_point, layout, 0, bindless_set_, {});
    }
}
