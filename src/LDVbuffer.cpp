#include "LDVbuffer.hpp"

#include <cassert>

#include "LDVconfig.hpp"
#include "LDVcontext.hpp"

namespace lets {
    void Buffer::create(Context *ctx, const BufferDesc &desc) {
        assert(desc.size > 0);
        context_ = ctx;
        size_ = desc.size;
        memory_ = desc.memory;

        const auto allocator = context_->get_allocator();

        const vk::BufferCreateInfo buffer_info{
            .size = desc.size,
            .usage = desc.usage |
                     vk::BufferUsageFlagBits::eTransferDst |
                     vk::BufferUsageFlagBits::eShaderDeviceAddress,
            .sharingMode = vk::SharingMode::eExclusive,
        };

        vma::AllocationCreateInfo alloc_info{};
        if (memory_ == MemoryType::Upload) {
            alloc_info.usage = vma::MemoryUsage::eAuto;
            alloc_info.flags = vma::AllocationCreateFlagBits::eHostAccessSequentialWrite |
                               vma::AllocationCreateFlagBits::eMapped;
        } else {
            alloc_info.usage = vma::MemoryUsage::eAutoPreferDevice;
        }

        const auto result = allocator.createBuffer(buffer_info, alloc_info);
        allocation_ = result.first;
        buffer_ = result.second;

        if (memory_ == MemoryType::Upload) {
            mapped_ = allocator.getAllocationInfo(allocation_).pMappedData;
        }

        const vk::BufferDeviceAddressInfo address_info{.buffer = buffer_};
        address_ = context_->get_device().getBufferAddress(address_info);
    }

    void Buffer::destroy() {
        if (buffer_) {
            context_->get_allocator().destroyBuffer(buffer_, allocation_);
            buffer_ = nullptr;
            allocation_ = nullptr;
            mapped_ = nullptr;
            address_ = 0;
            size_ = 0;
        }
    }

    void Buffer::set_data(const void *data, const vk::DeviceSize size, const vk::DeviceSize offset) const {
        assert(offset + size <= size_);
        const auto allocator = context_->get_allocator();

        // host-visible, write straight into the mapped memory
        if (memory_ == MemoryType::Upload) {
            std::memcpy(static_cast<std::byte *>(mapped_) + offset, data, size);
            allocator.flushAllocation(allocation_, offset, size); // no-op on coherent memory
            return;
        }

        // device local, staging buffer and copy
        const vk::BufferCreateInfo staging_info{
            .size = size,
            .usage = vk::BufferUsageFlagBits::eTransferSrc,
            .sharingMode = vk::SharingMode::eExclusive,
        };
        constexpr vma::AllocationCreateInfo staging_alloc{
            .flags = vma::AllocationCreateFlagBits::eHostAccessSequentialWrite |
                     vma::AllocationCreateFlagBits::eMapped,
            .usage = vma::MemoryUsage::eAuto,
        };
        const auto staging_pair = allocator.createBuffer(staging_info, staging_alloc);
        const vma::Allocation staging_allocation = staging_pair.first;
        const vk::Buffer staging = staging_pair.second;

        void *staging_data = allocator.getAllocationInfo(staging_allocation).pMappedData;
        std::memcpy(staging_data, data, size);
        allocator.flushAllocation(staging_allocation, 0, size);


        context_->submit_immediate_cmd([&](const vk::CommandBuffer cmd) {
            const vk::BufferCopy region{
                .srcOffset = 0,
                .dstOffset = offset,
                .size = size,
            };
            cmd.copyBuffer(staging, buffer_, region);

            // make the copy visible to whatever reads this buffer later
            const vk::BufferMemoryBarrier2 barrier{
                .srcStageMask = vk::PipelineStageFlagBits2::eCopy,
                .srcAccessMask = vk::AccessFlagBits2::eTransferWrite,
                .dstStageMask = vk::PipelineStageFlagBits2::eAllCommands,
                .dstAccessMask = vk::AccessFlagBits2::eMemoryRead,
                .buffer = buffer_,
                .offset = offset,
                .size = size,
            };
            const vk::DependencyInfo dependency{
                .bufferMemoryBarrierCount = 1,
                .pBufferMemoryBarriers = &barrier,
            };
            cmd.pipelineBarrier2(dependency);
        });

        // staging buffer is free to go
        allocator.destroyBuffer(staging, staging_allocation);
    }

    void FrameBuffer::create(Context *ctx, const vk::DeviceSize size) {
        constexpr vk::DeviceSize alignment = 256;
        size_ = size;
        stride_ = (size + alignment - 1) / alignment * alignment;

        const BufferDesc desc{
            .size = stride_ * frames_in_flight,
            .usage = vk::BufferUsageFlagBits::eStorageBuffer,
            .memory = MemoryType::Upload,
        };

        buffer_.create(ctx, desc);
    }

    void FrameBuffer::destroy() {
        buffer_.destroy();
    }

    void FrameBuffer::write(const std::uint32_t frame, const void *data, const vk::DeviceSize size) const {
        assert(frame < frames_in_flight && size <= size_);
        buffer_.set_data(data, size, frame * stride_);
    }

    vk::DeviceAddress FrameBuffer::address(const std::uint32_t frame) const {
        return buffer_.address() + frame * stride_;
    }
}
