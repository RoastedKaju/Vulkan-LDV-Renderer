#include "LDVrenderer.hpp"

#include "LDVcontext.hpp"

namespace lets {
    namespace {
        struct Sync {
            vk::PipelineStageFlags2 stage;
            vk::AccessFlags2 access;
        };

        Sync layout_sync(const vk::ImageLayout layout) {
            switch (layout) {
                case vk::ImageLayout::eColorAttachmentOptimal:
                    return {
                        .stage = vk::PipelineStageFlagBits2::eColorAttachmentOutput,
                        .access = vk::AccessFlagBits2::eColorAttachmentRead | vk::AccessFlagBits2::eColorAttachmentWrite
                    };
                case vk::ImageLayout::eDepthAttachmentOptimal:
                    return {
                        .stage = vk::PipelineStageFlagBits2::eEarlyFragmentTests | vk::PipelineStageFlagBits2::eLateFragmentTests,
                        .access = vk::AccessFlagBits2::eDepthStencilAttachmentRead | vk::AccessFlagBits2::eDepthStencilAttachmentWrite
                    };
                case vk::ImageLayout::eShaderReadOnlyOptimal:
                    return {
                        .stage = vk::PipelineStageFlagBits2::eFragmentShader | vk::PipelineStageFlagBits2::eComputeShader,
                        .access = vk::AccessFlagBits2::eShaderSampledRead
                    };
                default: // undefined, present
                    return {.stage = vk::PipelineStageFlagBits2::eNone, .access = vk::AccessFlagBits2::eNone};
            }
        }
    }

    void Renderer::create(Context *ctx) {
        context_ = ctx;
        const auto device = context_->get_device();

        // create command pool and buffer
        for (FrameResource &frame: frames_) {
            const vk::CommandPoolCreateInfo pool_info{
                .flags = vk::CommandPoolCreateFlagBits::eTransient,
                .queueFamilyIndex = context_->get_universal_queue_family(),
            };
            frame.command_pool = device.createCommandPool(pool_info);

            const vk::CommandBufferAllocateInfo alloc_info{
                .commandPool = frame.command_pool,
                .level = vk::CommandBufferLevel::ePrimary,
                .commandBufferCount = 1,
            };
            frame.command_buffer = device.allocateCommandBuffers(alloc_info).front();
        }
    }

    void Renderer::destroy() {
        const auto device = context_->get_device();
        device.waitIdle();

        for (FrameResource &frame: frames_) {
            if (frame.command_pool) {
                device.destroyCommandPool(frame.command_pool); // also frees the command buffer
                frame.command_pool = nullptr;
                frame.command_buffer = nullptr;
            }
        }
    }

    void Renderer::wait_idle() const {
        context_->get_device().waitIdle();
    }

    bool Renderer::begin_frame(Window &window) {
        target_window_ = &window;
        const auto device = context_->get_device();
        const auto timeline = context_->get_timeline_semaphore();
        FrameResource &frame = frames_[frame_index_];

        // wait until the GPU finished the last submit that used this slot
        vk::SemaphoreWaitInfo wait_info{};
        wait_info.setPSemaphores(&timeline);
        wait_info.setValues(frame.timeline_value);
        static_cast<void>(device.waitSemaphores(wait_info, UINT64_MAX));

        // acquire
        if (!target_window_->acquire(frame_index_, acquired_image_)) {
            return false;
        }

        // start recording
        device.resetCommandPool(frame.command_pool);
        constexpr vk::CommandBufferBeginInfo begin_info{
            .flags = vk::CommandBufferUsageFlagBits::eOneTimeSubmit,
        };
        const vk::CommandBuffer cmd = frame.command_buffer;
        cmd.begin(begin_info);

        // image undefined to color attachment
        transition(acquired_image_.image, vk::ImageAspectFlagBits::eColor,
                   vk::ImageLayout::eUndefined, vk::ImageLayout::eColorAttachmentOptimal,
                   vk::PipelineStageFlagBits2::eColorAttachmentOutput, vk::AccessFlagBits2::eNone,
                   vk::PipelineStageFlagBits2::eColorAttachmentOutput, vk::AccessFlagBits2::eColorAttachmentWrite);

        return true;
    }

    void Renderer::end_frame() {
        FrameResource &frame = frames_[frame_index_];
        const vk::CommandBuffer cmd = frame.command_buffer;

        // color attachment to present
        transition(acquired_image_.image, vk::ImageAspectFlagBits::eColor,
                   vk::ImageLayout::eColorAttachmentOptimal, vk::ImageLayout::ePresentSrcKHR,
                   vk::PipelineStageFlagBits2::eColorAttachmentOutput, vk::AccessFlagBits2::eColorAttachmentWrite,
                   vk::PipelineStageFlagBits2::eNone, vk::AccessFlagBits2::eNone);

        cmd.end();

        // submit
        frame.timeline_value = ++timeline_counter_;

        const vk::SemaphoreSubmitInfo wait{
            .semaphore = acquired_image_.wait,
            .stageMask = vk::PipelineStageFlagBits2::eColorAttachmentOutput,
        };

        const std::array signals{
            vk::SemaphoreSubmitInfo{
                .semaphore = acquired_image_.signal,
                .stageMask = vk::PipelineStageFlagBits2::eAllCommands,
            },
            vk::SemaphoreSubmitInfo{
                .semaphore = context_->get_timeline_semaphore(),
                .value = frame.timeline_value,
                .stageMask = vk::PipelineStageFlagBits2::eAllCommands,
            },
        };
        const vk::CommandBufferSubmitInfo cmd_info{.commandBuffer = cmd};

        const vk::SubmitInfo2 submit{
            .waitSemaphoreInfoCount = 1,
            .pWaitSemaphoreInfos = &wait,
            .commandBufferInfoCount = 1,
            .pCommandBufferInfos = &cmd_info,
            .signalSemaphoreInfoCount = static_cast<std::uint32_t>(signals.size()),
            .pSignalSemaphoreInfos = signals.data(),
        };

        const vk::Queue queue = context_->get_universal_queue();
        queue.submit2(submit);

        target_window_->present(queue);

        frame_index_ = (frame_index_ + 1) % frames_in_flight;

        // reset target window
        target_window_ = nullptr;
    }

    void Renderer::begin_pass(RenderTarget &target, const PassOptions &options) {
        assert(!active_target_ && "end_pass() missing before this begin_pass()");

        if (target.follows_swapchain()) {
            target.resize(acquired_image_.extent); // no-op unless the size changed
        }

        const auto load = options.clear ? vk::AttachmentLoadOp::eClear : vk::AttachmentLoadOp::eLoad;

        // colors
        std::array<vk::RenderingAttachmentInfo, RenderTarget::max_colors> colors{};
        std::uint32_t color_count = 0;

        const bool msaa = target.samples() != vk::SampleCountFlagBits::e1;

        const auto add_color = [&](Image &image, Image *resolve) {
            transition(image, vk::ImageLayout::eColorAttachmentOptimal);

            vk::RenderingAttachmentInfo attachment{
                .imageView = image.view(),
                .imageLayout = vk::ImageLayout::eColorAttachmentOptimal,
                .loadOp = load,
                .storeOp = vk::AttachmentStoreOp::eStore,
                .clearValue = vk::ClearValue{options.clear_color},
            };

            if (resolve) {
                attachment.resolveMode = vk::ResolveModeFlagBits::eAverage;
                attachment.resolveImageView = resolve->view();
                attachment.resolveImageLayout = vk::ImageLayout::eColorAttachmentOptimal;

                transition(*resolve, vk::ImageLayout::eColorAttachmentOptimal);
            }

            colors[color_count++] = attachment;
        };

        // swapchain color
        if (target.uses_swapchain()) {
            assert(!msaa && "Cannot use MSAA with swapchain, as its color and MSAA formats are empty");
            colors[color_count++] = vk::RenderingAttachmentInfo{
                .imageView = acquired_image_.view,
                .imageLayout = vk::ImageLayout::eColorAttachmentOptimal,
                .loadOp = load,
                .storeOp = vk::AttachmentStoreOp::eStore,
                .clearValue = vk::ClearValue{options.clear_color},
            };
        }

        // owned color attachments
        for (std::size_t i = 0; i < target.colors().size(); ++i) {
            if (msaa) {
                add_color(target.get_msaa_colors()[i], &target.colors()[i]);
            } else {
                add_color(target.colors()[i], nullptr);
            }
        }

        // depth
        vk::RenderingAttachmentInfo depth{};
        if (target.has_depth()) {
            transition(target.depth(), vk::ImageLayout::eDepthAttachmentOptimal);
            depth = vk::RenderingAttachmentInfo{
                .imageView = target.depth().view(),
                .imageLayout = vk::ImageLayout::eDepthAttachmentOptimal,
                .loadOp = load,
                .storeOp = options.store_depth ? vk::AttachmentStoreOp::eStore : vk::AttachmentStoreOp::eDontCare,
                .clearValue = vk::ClearValue{vk::ClearDepthStencilValue{.depth = options.clear_depth, .stencil = 0}},
            };
        }

        // begin
        const vk::Extent2D extent = target.extent();

        const vk::RenderingInfo rendering{
            .renderArea = {.offset = {.x = 0, .y = 0}, .extent = extent},
            .layerCount = 1,
            .colorAttachmentCount = color_count,
            .pColorAttachments = colors.data(),
            .pDepthAttachment = target.has_depth() ? &depth : nullptr,
        };
        cmd().beginRendering(rendering);

        // flipped viewport, Y up
        const vk::Viewport viewport{
            .x = 0.0f,
            .y = static_cast<float>(extent.height),
            .width = static_cast<float>(extent.width),
            .height = -static_cast<float>(extent.height),
            .minDepth = 0.0f,
            .maxDepth = 1.0f,
        };
        cmd().setViewport(0, viewport);
        cmd().setScissor(0, vk::Rect2D{.offset = {.x = 0, .y = 0}, .extent = extent});

        active_target_ = &target;
    }

    void Renderer::end_pass() {
        assert(active_target_ && "begin_pass() missing before this end_pass()");

        cmd().endRendering();

        // owned color images are ready to be sampled by the next pass
        for (Image &image: active_target_->colors()) {
            transition(image, vk::ImageLayout::eShaderReadOnlyOptimal);
        }
        active_target_ = nullptr;
    }

    void Renderer::transition(const vk::Image image, const vk::ImageAspectFlags aspect,
                              const vk::ImageLayout old_layout, const vk::ImageLayout new_layout,
                              const vk::PipelineStageFlags2 src_stage, const vk::AccessFlags2 src_access,
                              const vk::PipelineStageFlags2 dst_stage, const vk::AccessFlags2 dst_access) const {
        const vk::ImageMemoryBarrier2 barrier{
            .srcStageMask = src_stage,
            .srcAccessMask = src_access,
            .dstStageMask = dst_stage,
            .dstAccessMask = dst_access,
            .oldLayout = old_layout,
            .newLayout = new_layout,
            .image = image,
            .subresourceRange = {
                .aspectMask = aspect,
                .levelCount = 1,
                .layerCount = 1,
            },
        };
        const vk::DependencyInfo dependency{
            .imageMemoryBarrierCount = 1,
            .pImageMemoryBarriers = &barrier,
        };
        cmd().pipelineBarrier2(dependency);
    }

    void Renderer::transition(Image &image, const vk::ImageLayout new_layout) const {
        const vk::ImageLayout old_layout = image.layout();
        if (old_layout == new_layout) {
            return;
        }
        const Sync src = layout_sync(old_layout);
        const Sync dst = layout_sync(new_layout);
        transition(image.handle(), image.aspect(), old_layout,
                   new_layout, src.stage, src.access,
                   dst.stage, dst.access);
        image.set_layout(new_layout);
    }
}
