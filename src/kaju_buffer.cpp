#include <kaju_buffer.h>
#include <kaju_device_manager.h>

#include <iostream>

namespace kaju
{
    namespace raii
    {
        Buffer::Buffer(DeviceManager &device_manager, const BufferCreationStruct &creation)
        {
            device_manager_ = &device_manager;
            creation_ = creation;

            create();
        }

        Buffer::~Buffer()
        {
            destroy();
        }

        Buffer::Buffer(Buffer &&other) noexcept : device_manager_(other.device_manager_),
                                                  buffer_(other.buffer_),
                                                  allocation_(other.allocation_),
                                                  creation_(other.creation_),
                                                  mapped_(other.mapped_)

        {
            other.buffer_ = nullptr;
            other.allocation_ = nullptr;
            other.mapped_ = nullptr;
        }

        Buffer &Buffer::operator=(Buffer &&other) noexcept
        {
            if (this != &other)
            {
                destroy();
                device_manager_ = other.device_manager_;
                buffer_ = other.buffer_;
                allocation_ = other.allocation_;
                creation_ = other.creation_;
                mapped_ = other.mapped_;
                other.buffer_ = nullptr;
                other.allocation_ = nullptr;
                other.mapped_ = nullptr;
            }
            return *this;
        }

        // passing size again allows for partial writes
        void Buffer::write(const void *data, vk::DeviceSize size, vk::DeviceSize offset)
        {
            assert(offset + size <= creation_.size && "Buffer write out of range");

            switch (creation_.memory_type)
            {
            case BufferMemoryType::GPU_ONLY:
                stage(data, size, offset);
                break;

            case BufferMemoryType::CPU_TO_GPU:
                device_manager_->get_allocator().copyMemoryToAllocation(data, allocation_, offset, size);
                break;

            case BufferMemoryType::GPU_TO_CPU:
                assert(false && "Cannot write to a readback buffer");
                break;

            default:
                break;
            }
        }

        vma::AllocationCreateInfo Buffer::find_memory_type()
        {
            vma::AllocationCreateInfo alloc_info{
                .usage = vma::MemoryUsage::eAuto,
            };

            switch (creation_.memory_type)
            {
            case BufferMemoryType::GPU_ONLY:
                alloc_info.flags = {}; // eAuto + no host access flags means device-local
                break;

            case BufferMemoryType::CPU_TO_GPU:
                alloc_info.flags = vma::AllocationCreateFlagBits::eHostAccessSequentialWrite |
                                   vma::AllocationCreateFlagBits::eMapped;
                break;

            case BufferMemoryType::GPU_TO_CPU:
                alloc_info.flags = vma::AllocationCreateFlagBits::eHostAccessRandom |
                                   vma::AllocationCreateFlagBits::eMapped;
                break;

            default:
                break;
            }

            return alloc_info;
        }

        void Buffer::create()
        {
            const auto device = device_manager_->get_device();

            vk::BufferCreateInfo create_info{
                .size = creation_.size,
                .usage = creation_.usage,
                .sharingMode = creation_.sharing_mode,
            };

            auto alloc_info = find_memory_type();

            vma::AllocationInfo info{};
            std::tie(allocation_, buffer_) = device_manager_->get_allocator().createBuffer(create_info, alloc_info, info);
            mapped_ = info.pMappedData; // null for GPU_ONLY

            std::cout << "Buffer created\n";
        }

        void Buffer::stage(const void *data, vk::DeviceSize size, vk::DeviceSize offset)
        {
            const auto device = device_manager_->get_device();

            BufferCreationStruct staging_creation{
                .memory_type = BufferMemoryType::CPU_TO_GPU,
                .size = size,
                .usage = vk::BufferUsageFlagBits::eTransferSrc,
            };

            Buffer staging{*device_manager_, staging_creation};
            staging.write(data, size);

            // one time command buffer and transient pool
            vk::CommandPoolCreateInfo pool_info{
                .flags = vk::CommandPoolCreateFlagBits::eTransient,
                .queueFamilyIndex = device_manager_->get_universal_queue_family(),
            };
            vk::CommandPool pool = device.createCommandPool(pool_info);

            vk::CommandBufferAllocateInfo alloc_info{
                .commandPool = pool,
                .level = vk::CommandBufferLevel::ePrimary,
                .commandBufferCount = 1,
            };
            vk::CommandBuffer cmd = device.allocateCommandBuffers(alloc_info).at(0);

            vk::CommandBufferBeginInfo begin_info{.flags = vk::CommandBufferUsageFlagBits::eOneTimeSubmit};
            cmd.begin(begin_info);
            cmd.copyBuffer(staging.get_buffer(), buffer_, vk::BufferCopy{0, offset, size});
            cmd.end();

            // submit, signal timeline, wait on CPU
            const std::uint64_t value = device_manager_->next_timeline_value();
            vk::CommandBufferSubmitInfo cmd_info{.commandBuffer = cmd};
            vk::SemaphoreSubmitInfo signal{
                .semaphore = device_manager_->get_timeline_semaphore(),
                .value = value,
                .stageMask = vk::PipelineStageFlagBits2::eAllCommands,
            };
            vk::SubmitInfo2 submit{
                .commandBufferInfoCount = 1,
                .pCommandBufferInfos = &cmd_info,
                .signalSemaphoreInfoCount = 1,
                .pSignalSemaphoreInfos = &signal,
            };

            const auto result = device_manager_->get_universal_queue().submit2(1, &submit, nullptr);
            if (result != vk::Result::eSuccess)
            {
                std::cerr << "Submit-2 failed\n";
            }

            device_manager_->wait_timeline(value);

            device.destroyCommandPool(pool);
        }

        void Buffer::destroy()
        {
            if (buffer_)
            {
                device_manager_->get_allocator().destroyBuffer(buffer_, allocation_);
                buffer_ = nullptr;
                allocation_ = nullptr;
                mapped_ = nullptr;
                std::cout << "Buffer destroyed\n";
            }
        }

    } // namespace raii
} // namespace kaju
