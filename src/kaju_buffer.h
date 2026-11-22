#pragma once

#include <kaju_config.h>
#include <kaju_device_manager.h>

#include <vulkan/vulkan.hpp>
#include <vk_mem_alloc.hpp>

namespace kaju
{
    enum class BufferMemoryType
    {
        GPU_ONLY,   // device-local, filled via staging
        CPU_TO_GPU, // host-visible, persistently mapped (staging, per-frame uniforms)
        GPU_TO_CPU, // readback
    };

    struct BufferCreationStruct
    {
        BufferMemoryType memory_type{BufferMemoryType::CPU_TO_GPU};
        vk::DeviceSize size{0};
        vk::BufferUsageFlags usage{vk::BufferUsageFlagBits::eVertexBuffer};
        vk::SharingMode sharing_mode{vk::SharingMode::eExclusive};
    };

    namespace raii
    {
        // class DeviceManager;
        // class DescriptorManager;

        class Buffer
        {
        public:
            Buffer(DeviceManager &device_manager, const BufferCreationStruct &creation);
            ~Buffer();

            Buffer(const Buffer &) = delete;
            Buffer &operator=(const Buffer &) = delete;

            Buffer(Buffer &&other) noexcept;
            Buffer &operator=(Buffer &&other) noexcept;

            /**
             * CPU to GPU doesn't trigger stagging buffer,
             * GPU only makes a stagging buffer automatically use eTransferDst flag in usage field in creation struct.
             */
            void write(const void *data, vk::DeviceSize size, vk::DeviceSize offset = 0);

            DeviceManager *get_device_manager() const { return device_manager_; }
            vk::Buffer get_buffer() const { return buffer_; }
            vma::Allocation get_allocation() const { return allocation_; }
            void *get_mapped() const { return mapped_; }

        private:
            vma::AllocationCreateInfo find_memory_type();
            void create();
            void stage(const void *data, vk::DeviceSize size, vk::DeviceSize offset);
            void destroy();

            DeviceManager *device_manager_{nullptr};
            BufferCreationStruct creation_{};

            vk::Buffer buffer_{nullptr};
            vma::Allocation allocation_{nullptr};
            void *mapped_{nullptr};
        };

        template <typename T>
        class UniformBuffer
        {
        public:
            UniformBuffer(DeviceManager &device_manager, DescriptorManager &descriptor_manager)
            {
                device_manager_ = &device_manager;
                descriptor_manager_ = &descriptor_manager;

                BufferCreationStruct creation{
                    .memory_type = BufferMemoryType::CPU_TO_GPU,
                    .size = sizeof(T),
                    .usage = vk::BufferUsageFlagBits::eUniformBuffer,
                };

                buffers_.reserve(config::FRAMES_IN_FLIGHT);
                for (std::uint32_t i = 0; i < config::FRAMES_IN_FLIGHT; ++i)
                {
                    buffers_.emplace_back(device_manager, creation);
                }

                // allocate sets
                std::vector<vk::DescriptorSetLayout> layouts(config::FRAMES_IN_FLIGHT, descriptor_manager.get_ubo_set_layout());
                vk::DescriptorSetAllocateInfo alloc_info{
                    .descriptorPool = descriptor_manager.get_ubo_pool(),
                    .descriptorSetCount = (std::uint32_t)layouts.size(),
                    .pSetLayouts = layouts.data(),
                };

                desc_sets_ = device_manager.get_device().allocateDescriptorSets(alloc_info);

                for (std::size_t i = 0; i < config::FRAMES_IN_FLIGHT; ++i)
                {
                    vk::DescriptorBufferInfo buffer_info{
                        .buffer = buffers_[i].get_buffer(),
                        .offset = 0,
                        .range = sizeof(T),
                    };

                    vk::WriteDescriptorSet descriptor_write{
                        .dstSet = desc_sets_[i],
                        .dstBinding = 0,
                        .dstArrayElement = 0,
                        .descriptorCount = 1,
                        .descriptorType = vk::DescriptorType::eUniformBuffer,
                        .pBufferInfo = &buffer_info,
                    };

                    device_manager.get_device().updateDescriptorSets(descriptor_write, {});
                }
            }

            void write(std::uint32_t frame, const T &value)
            {
                buffers_.at(frame).write(&value, sizeof(T));
            }

            vk::Buffer get_buffer(const std::uint32_t frame) const { return buffers_.at(frame).get_buffer(); }
            static constexpr vk::DeviceSize size() { return sizeof(T); }
            std::vector<vk::DescriptorSet> &get_desc_sets() const { return desc_sets_; }
            vk::DescriptorSet get_desc_set(const std::uint32_t frame) { return desc_sets_.at(frame); }

        private:
            DeviceManager *device_manager_;
            DescriptorManager *descriptor_manager_;

            std::vector<Buffer> buffers_;
            std::vector<vk::DescriptorSet> desc_sets_;
        };

    } // namespace raii
} // namespace kaju
