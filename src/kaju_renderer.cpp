#include <kaju_renderer.h>
#include <kaju_device_manager.h>
#include <kaju_surface.h>
#include <kaju_pipeline.h>
#include <kaju_buffer.h>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <iostream>
#include <chrono>

namespace kaju
{
    namespace raii
    {
        Renderer::Renderer(DeviceManager &device_manager)
        {
            device_manager_ = &device_manager;

            const auto device = device_manager_->get_device();

            vk::CommandPoolCreateInfo pool_info{
                .flags = vk::CommandPoolCreateFlagBits::eTransient,
                .queueFamilyIndex = device_manager_->get_universal_queue_family(),
            };

            // create command pools and buffers
            for (auto &slot : frame_slots_)
            {
                slot.pool = device.createCommandPool(pool_info);

                vk::CommandBufferAllocateInfo alloc_info{
                    .commandPool = slot.pool,
                    .level = vk::CommandBufferLevel::ePrimary,
                    .commandBufferCount = 1,
                };

                slot.cmd = device.allocateCommandBuffers(alloc_info).at(0);
            }

            std::cout << "Renderer created\n";
        }

        Renderer::~Renderer()
        {
            const auto device = device_manager_->get_device();

            for (auto &slot : frame_slots_)
            {
                device.destroyCommandPool(slot.pool); // frees its command buffer as well
            }

            std::cout << "Renderer destroyed\n";
        }

        bool Renderer::draw(Surface *surface, Pipeline *pipeline, Buffer *vert_buffer, Buffer *index_buffer,
                            PerFrameBuffer<UBOModelViewProjection> *ubo, const std::uint32_t indices)
        {
            const auto swapchain = surface->get_swapchain();

            // handle a pending resize before touching any frame state
            if (swapchain->needs_swapchain_recreate() && !swapchain->recreate_swapchain())
            {
                return true;
            }

            const auto device = device_manager_->get_device();
            FrameSlot &slot = frame_slots_[frame_index_];

            // wait for GPU to finish this slot's previous submit
            if (!device_manager_->wait_timeline(slot.timeline_value))
            {
                return false;
            }

            // acquire next swapchain image
            std::uint32_t image_index = 0;
            const auto status = swapchain->acquire_next_image(frame_index_, image_index);
            if (status == vk::Result::eErrorOutOfDateKHR || status == vk::Result::eSuboptimalKHR)
            {
                swapchain->recreate_swapchain();
                return true;
            }

            if (status != vk::Result::eSuccess)
            {
                return false;
            }

            // update UBO
            static auto start_time = std::chrono::high_resolution_clock::now();
            auto curr_time = std::chrono::high_resolution_clock::now();
            float time = std::chrono::duration<float, std::chrono::seconds::period>(curr_time - start_time).count();
            UBOModelViewProjection mvp{};

            mvp.model = glm::mat4(1.0f);
            mvp.model = glm::rotate(mvp.model, glm::radians(90.0f), glm::vec3(1, 0, 0));
            mvp.view = glm::lookAt(glm::vec3(2.0f, 2.0f, 2.0f), glm::vec3(0.0f), glm::vec3(0.0f, 1.0f, 0.0f));
            mvp.proj = glm::perspective(glm::radians(45.0f), static_cast<float>(swapchain->get_extent().width) / static_cast<float>(swapchain->get_extent().height), 0.1f, 10.0f);
            ubo->update(frame_index_, mvp);

            // record, first wipe clean the old command pool
            // populate with fresh draw commands
            device.resetCommandPool(slot.pool);
            record(slot.cmd, surface, pipeline, vert_buffer, index_buffer, image_index, ubo, indices);

            // submit
            slot.timeline_value = device_manager_->next_timeline_value();

            // wait for swapchain image to become available before writing to it
            vk::SemaphoreSubmitInfo wait_sem{
                .semaphore = swapchain->get_acquire_semaphore(frame_index_),
                .stageMask = vk::PipelineStageFlagBits2::eColorAttachmentOutput,
            };

            // signal when rendering can complete so present can happen
            // update the global timeline semaphore, telling CPU later that this frame slot's execution has finished
            std::array signal_sems{
                vk::SemaphoreSubmitInfo{
                    .semaphore = swapchain->get_render_done_semaphore(image_index),
                    .stageMask = vk::PipelineStageFlagBits2::eAllCommands,
                },
                vk::SemaphoreSubmitInfo{
                    .semaphore = device_manager_->get_timeline_semaphore(),
                    .value = slot.timeline_value,
                    .stageMask = vk::PipelineStageFlagBits2::eAllCommands,
                },
            };

            vk::CommandBufferSubmitInfo cmd_info{.commandBuffer = slot.cmd};

            vk::SubmitInfo2 submit{
                .waitSemaphoreInfoCount = 1,
                .pWaitSemaphoreInfos = &wait_sem,
                .commandBufferInfoCount = 1,
                .pCommandBufferInfos = &cmd_info,
                .signalSemaphoreInfoCount = (std::uint32_t)signal_sems.size(),
                .pSignalSemaphoreInfos = signal_sems.data(),
            };
            const auto result = device_manager_->get_universal_queue().submit2(1, &submit, nullptr);
            if (result != vk::Result::eSuccess)
            {
                std::cerr << "Submit-2 failed\n";
            }

            // present
            const auto present_result = swapchain->present(device_manager_->get_universal_queue(), image_index);
            if (present_result == vk::Result::eErrorOutOfDateKHR || present_result == vk::Result::eSuboptimalKHR)
            {
                swapchain->request_swapchain_recreate();
            }
            else if (present_result != vk::Result::eSuccess)
            {
                return false;
            }

            frame_index_ = (frame_index_ + 1) % config::FRAMES_IN_FLIGHT;
            return true;
        }

        void Renderer::record(vk::CommandBuffer cmd,
                              Surface *surface, Pipeline *pipeline,
                              Buffer *vert_buffer, Buffer *index_buffer,
                              std::uint32_t image_index,
                              PerFrameBuffer<UBOModelViewProjection> *ubo,
                              const std::uint32_t indices)
        {
            const auto swapchain = surface->get_swapchain();
            const vk::Image image = swapchain->get_image(image_index);
            const vk::Extent2D extent = swapchain->get_extent();

            cmd.begin({.flags = vk::CommandBufferUsageFlagBits::eOneTimeSubmit});

            // temporary lambda
            auto transition = [&](vk::ImageLayout old_layout, vk::ImageLayout new_layout,
                                  vk::PipelineStageFlags2 src_stage, vk::AccessFlags2 src_access,
                                  vk::PipelineStageFlags2 dst_stage, vk::AccessFlags2 dst_access)
            {
                vk::ImageMemoryBarrier2 barrier{
                    .srcStageMask = src_stage,
                    .srcAccessMask = src_access,
                    .dstStageMask = dst_stage,
                    .dstAccessMask = dst_access,
                    .oldLayout = old_layout,
                    .newLayout = new_layout,
                    .srcQueueFamilyIndex = vk::QueueFamilyIgnored, // must be set explicitly
                    .dstQueueFamilyIndex = vk::QueueFamilyIgnored,
                    .image = image,
                    .subresourceRange = {vk::ImageAspectFlagBits::eColor, 0, 1, 0, 1},
                };
                cmd.pipelineBarrier2({.imageMemoryBarrierCount = 1, .pImageMemoryBarriers = &barrier});
            };

            // undefined -> color attachment. src stage matches the acquire semaphore's wait stage.
            transition(vk::ImageLayout::eUndefined, vk::ImageLayout::eColorAttachmentOptimal,
                       vk::PipelineStageFlagBits2::eColorAttachmentOutput, {},
                       vk::PipelineStageFlagBits2::eColorAttachmentOutput,
                       vk::AccessFlagBits2::eColorAttachmentWrite);

            vk::RenderingAttachmentInfo color{
                .imageView = swapchain->get_image_view(image_index),
                .imageLayout = vk::ImageLayout::eColorAttachmentOptimal,
                .loadOp = vk::AttachmentLoadOp::eClear,
                .storeOp = vk::AttachmentStoreOp::eStore,
                .clearValue = vk::ClearValue{vk::ClearColorValue{std::array{0.02f, 0.02f, 0.03f, 1.0f}}},
            };

            // undefined -> depth attachment
            vk::ImageMemoryBarrier2 depth_barrier{
                .srcStageMask = vk::PipelineStageFlagBits2::eEarlyFragmentTests |
                                vk::PipelineStageFlagBits2::eLateFragmentTests,
                .srcAccessMask = vk::AccessFlagBits2::eDepthStencilAttachmentWrite,
                .dstStageMask = vk::PipelineStageFlagBits2::eEarlyFragmentTests |
                                vk::PipelineStageFlagBits2::eLateFragmentTests,
                .dstAccessMask = vk::AccessFlagBits2::eDepthStencilAttachmentRead |
                                 vk::AccessFlagBits2::eDepthStencilAttachmentWrite,
                .oldLayout = vk::ImageLayout::eUndefined,
                .newLayout = vk::ImageLayout::eDepthAttachmentOptimal,
                .srcQueueFamilyIndex = vk::QueueFamilyIgnored,
                .dstQueueFamilyIndex = vk::QueueFamilyIgnored,
                .image = swapchain->get_depth_image(),
                .subresourceRange = {vk::ImageAspectFlagBits::eDepth, 0, 1, 0, 1},
            };

            vk::RenderingAttachmentInfo depth{
                .imageView = swapchain->get_depth_view(),
                .imageLayout = vk::ImageLayout::eDepthAttachmentOptimal,
                .loadOp = vk::AttachmentLoadOp::eClear,
                .storeOp = vk::AttachmentStoreOp::eDontCare,
                .clearValue = vk::ClearValue{vk::ClearDepthStencilValue{1.0f, 0}},
            };

            cmd.pipelineBarrier2({.imageMemoryBarrierCount = 1, .pImageMemoryBarriers = &depth_barrier});

            cmd.beginRendering({
                .renderArea = {{0, 0}, extent},
                .layerCount = 1,
                .colorAttachmentCount = 1,
                .pColorAttachments = &color,
                .pDepthAttachment = &depth,
            });

            cmd.bindPipeline(vk::PipelineBindPoint::eGraphics, pipeline->get_pipeline());
            // TODO: use array binding instead it will save you a bind call
            const auto *descriptor_manager = device_manager_->get_descriptor_manager();
            cmd.bindDescriptorSets(vk::PipelineBindPoint::eGraphics, pipeline->get_pipeline_layout(), 0, descriptor_manager->frame_set(frame_index_), {});
            cmd.bindDescriptorSets(vk::PipelineBindPoint::eGraphics, pipeline->get_pipeline_layout(), 1, descriptor_manager->image_set_temp, {});
            cmd.bindDescriptorSets(vk::PipelineBindPoint::eGraphics, pipeline->get_pipeline_layout(), 2, descriptor_manager->get_bindless_set(), {});
            // cmd.bindDescriptorSets(vk::PipelineBindPoint::eGraphics, pipeline->get_pipeline_layout(), 1, ubo_color->get_desc_set(frame_index_), {});

            cmd.setViewport(0, vk::Viewport{0.0f, (float)extent.height, (float)extent.width, -(float)extent.height, 0.0f, 1.0f});
            cmd.setScissor(0, vk::Rect2D{{0, 0}, extent});

            cmd.bindVertexBuffers(0, vert_buffer->get_buffer(), {0});
            cmd.bindIndexBuffer(index_buffer->get_buffer(), 0, vk::IndexType::eUint32);
            cmd.drawIndexed(indices, 1, 0, 0, 0);
            // cmd.draw(3, 1, 0, 0);

            cmd.endRendering();

            // attachment -> present
            transition(vk::ImageLayout::eColorAttachmentOptimal, vk::ImageLayout::ePresentSrcKHR,
                       vk::PipelineStageFlagBits2::eColorAttachmentOutput,
                       vk::AccessFlagBits2::eColorAttachmentWrite,
                       vk::PipelineStageFlagBits2::eNone, {});

            cmd.end();
        }
    } // namespace raii
} // namespace kaju