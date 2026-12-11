#pragma once

#include <vulkan/vulkan.hpp>
#include <vk_mem_alloc.hpp>

namespace lets {
    class Context;

    enum class MemoryType {
        Device, // GPU-only for meshes and static data
        Upload, // host-visible and persistently mapped
    };

    /**
     * eTransferDst and eShaderDeviceAddress are always added
     */
    struct BufferDesc {
        vk::DeviceSize size{0};
        vk::BufferUsageFlags usage{};
        MemoryType memory{MemoryType::Device};
    };

    class Buffer {
    public:
        void create(Context *ctx, const BufferDesc &desc);

        void destroy();

        void set_data(const void *data, vk::DeviceSize size, vk::DeviceSize offset = 0) const;

        [[nodiscard]] vk::Buffer handle() const { return buffer_; }
        [[nodiscard]] vk::DeviceSize size() const { return size_; }
        [[nodiscard]] vk::DeviceAddress address() const { return address_; }
        [[nodiscard]] void *mapped() const { return mapped_; } // null for Device buffers

    private:
        Context *context_{nullptr};
        vk::Buffer buffer_{nullptr};
        vma::Allocation allocation_{nullptr};
        vk::DeviceSize size_{0};
        vk::DeviceAddress address_{0};
        void *mapped_{nullptr};
        MemoryType memory_{MemoryType::Device};
    };

    /**
     * One Upload buffer holds one slice per frame in flight. You write the current slice and pass its address.
     */
    class FrameBuffer {
    public:
        void create(Context *ctx, vk::DeviceSize size);

        void destroy();

        void write(std::uint32_t frame, const void *data, vk::DeviceSize size) const;

        [[nodiscard]] vk::DeviceAddress address(std::uint32_t frame) const;

    private:
        Buffer buffer_{};
        vk::DeviceSize size_{0};
        vk::DeviceSize stride_{0};
    };
}
