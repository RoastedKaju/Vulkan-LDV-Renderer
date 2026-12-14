#include "LDVbuffer.hpp"

#include <cassert>

#include "LDVcommon.hpp"
#include "LDVcontext.hpp"

namespace lets {
    void Buffer::create(Context *ctx, const BufferDesc &desc) {
        assert(ctx != nullptr);
        assert(desc.size > 0);
        assert(!desc.dynamic || desc.alignment > 0);

        context_ = ctx;
        size_ = desc.size;
        memory_ = desc.memory;
        dynamic_ = desc.dynamic;

        // calculate the size of one frame's region
        stride_ = size_;
        if (dynamic_) {
            const vk::DeviceSize alignment = desc.alignment;
            stride_ = ((size_ + alignment - 1) / alignment) * alignment;
        }

        // allocate either one region or one region per frame
        const vk::DeviceSize allocation_size = stride_ * (dynamic_ ? frames_in_flight : 1);

        const auto allocator = context_->get_allocator();

        const vk::BufferCreateInfo buffer_info{
            .size = allocation_size,
            .usage = desc.usage | vk::BufferUsageFlagBits::eTransferDst | vk::BufferUsageFlagBits::eShaderDeviceAddress,
            .sharingMode = vk::SharingMode::eExclusive,
        };

        vma::AllocationCreateInfo alloc_info{};

        if (memory_ == MemoryType::Upload) {
            alloc_info.usage = vma::MemoryUsage::eAuto;
            alloc_info.flags = vma::AllocationCreateFlagBits::eHostAccessSequentialWrite | vma::AllocationCreateFlagBits::eMapped;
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
            stride_ = 0;

            context_ = nullptr;
            dynamic_ = false;
            memory_ = MemoryType::Device;
        }
    }

    void Buffer::set_data(const void *data, const vk::DeviceSize size, const vk::DeviceSize offset, std::uint32_t frame) const {
        assert(buffer_);
        assert(data != nullptr);
        assert(offset <= size_);
        assert(size <= size_ - offset);

        if (dynamic_) {
            assert(frame < frames_in_flight);
        } else {
            assert(frame == 0);
        }

        // calculate the absolute offset inside the allocation
        const vk::DeviceSize buffer_offset = (dynamic_ ? stride_ * frame : 0) + offset;
        const auto allocator = context_->get_allocator();

        // host-visible write directly into mapped memory
        if (memory_ == MemoryType::Upload) {
            std::memcpy(static_cast<std::byte *>(mapped_) + buffer_offset, data, size);
            allocator.flushAllocation(allocation_, buffer_offset, size);
            return;
        }

        // device-local, create a staging buffer and copy
        const vk::BufferCreateInfo staging_info{
            .size = size,
            .usage = vk::BufferUsageFlagBits::eTransferSrc,
            .sharingMode = vk::SharingMode::eExclusive,
        };

        constexpr vma::AllocationCreateInfo staging_alloc{
            .flags = vma::AllocationCreateFlagBits::eHostAccessSequentialWrite | vma::AllocationCreateFlagBits::eMapped,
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
                .dstOffset = buffer_offset,
                .size = size,
            };

            cmd.copyBuffer(staging, buffer_, region);

            const vk::BufferMemoryBarrier2 barrier{
                .srcStageMask = vk::PipelineStageFlagBits2::eCopy,
                .srcAccessMask = vk::AccessFlagBits2::eTransferWrite,
                .dstStageMask = vk::PipelineStageFlagBits2::eAllCommands,
                .dstAccessMask = vk::AccessFlagBits2::eMemoryRead,
                .buffer = buffer_,
                .offset = buffer_offset,
                .size = size,
            };

            const vk::DependencyInfo dependency{
                .bufferMemoryBarrierCount = 1,
                .pBufferMemoryBarriers = &barrier,
            };

            cmd.pipelineBarrier2(dependency);
        });

        allocator.destroyBuffer(staging, staging_allocation);
    }
}
