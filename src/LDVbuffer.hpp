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
     * Dynamic flag for marking the buffer volatile, useful for per-frame data
     */
    struct BufferDesc {
        vk::DeviceSize size{0};
        vk::BufferUsageFlags usage{};
        MemoryType memory{MemoryType::Device};
        bool dynamic{false};
        vk::DeviceSize alignment{256};
    };

    /**
     * When using buffers via BDA and pushing the address via Push Constants use storage buffers.
     * Keep uniform type for traditional descriptor backed uniform buffers.
     * Another distinction when you should UBO over SSBO is when the data is read only, but even still if you are sending address via PC use storage flag.
     * You can also use BDA storage buffer if you ever decide to do vertex pulling.
     * 
     */
    class Buffer {
    public:
        void create(Context *ctx, const BufferDesc &desc);

        void destroy();

        // offset is relative to the selected frame's region
        void set_data(const void *data, vk::DeviceSize size, vk::DeviceSize offset = 0, std::uint32_t frame = 0) const;

        [[nodiscard]] vk::DeviceAddress address(const std::uint32_t frame = 0) const {
            return address_ + (dynamic_ ? stride_ * frame : 0);
        }

        [[nodiscard]] vk::Buffer handle() const { return buffer_; }
        [[nodiscard]] vk::DeviceSize size() const { return size_; }
        [[nodiscard]] vk::DeviceSize stride() const { return stride_; }
        [[nodiscard]] bool is_per_frame() const { return dynamic_; }
        [[nodiscard]] void *mapped() const { return mapped_; } // null for Device buffers

    private:
        Context *context_{nullptr};
        vk::Buffer buffer_{nullptr};
        vma::Allocation allocation_{nullptr};
        vk::DeviceSize size_{0};
        vk::DeviceSize stride_{0};
        bool dynamic_{false};
        vk::DeviceAddress address_{0};
        void *mapped_{nullptr};
        MemoryType memory_{MemoryType::Device};
    };
}
