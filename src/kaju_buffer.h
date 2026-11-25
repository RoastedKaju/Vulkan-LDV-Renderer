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
        class PerFrameBuffer
        {
        public:
            PerFrameBuffer(DeviceManager &device_manager, uint32_t binding)
            {
                BufferCreationStruct creation{};
                creation.size = sizeof(T);
                creation.usage = vk::BufferUsageFlagBits::eUniformBuffer;
                creation.memory_type = BufferMemoryType::CPU_TO_GPU;

                buffers_.reserve(config::FRAMES_IN_FLIGHT);
                for (uint32_t i = 0; i < config::FRAMES_IN_FLIGHT; ++i)
                {
                    buffers_.emplace_back(device_manager, creation);
                }

                // connect to descriptor managers frame sets
                const auto *descriptor_manager = device_manager.get_descriptor_manager();

                std::array<vk::DescriptorBufferInfo, config::FRAMES_IN_FLIGHT> buffer_infos;
                std::array<vk::WriteDescriptorSet, config::FRAMES_IN_FLIGHT> writes;

                for (uint32_t i = 0; i < config::FRAMES_IN_FLIGHT; ++i)
                {
                    buffer_infos[i] = vk::DescriptorBufferInfo{buffers_[i].get_buffer(), 0, sizeof(T)};

                    writes[i] = vk::WriteDescriptorSet{};
                    writes[i].dstSet = descriptor_manager->frame_set(i);
                    writes[i].dstBinding = binding;
                    writes[i].descriptorType = vk::DescriptorType::eUniformBuffer;
                    writes[i].descriptorCount = 1;
                    writes[i].pBufferInfo = &buffer_infos[i];
                }

                device_manager.get_device().updateDescriptorSets(writes, {});
            }

            void update(uint32_t frame, const T &value)
            {
                buffers_[frame].write(&value, sizeof(T));
            }

            vk::Buffer buffer(uint32_t frame) const { return buffers_[frame].get_buffer(); }
            static constexpr vk::DeviceSize size() { return sizeof(T); }

        private:
            std::vector<Buffer> buffers_;
        };
    } // namespace raii
} // namespace kaju
