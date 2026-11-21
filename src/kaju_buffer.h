#pragma once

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
        class DeviceManager;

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

    } // namespace raii
} // namespace kaju
