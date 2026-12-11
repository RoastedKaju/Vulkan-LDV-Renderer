#pragma once

#include <vulkan/vulkan.hpp>

#include <array>
#include <initializer_list>

#include "LDVconfig.hpp"
#include "LDVwindow.hpp"
#include "LDVimage.hpp"

namespace lets {
    class Context;

    struct PassOptions {
        vk::ClearColorValue clear_color{std::array{0.0f, 0.0f, 0.0f, 1.0f}};
        float clear_depth{1.0f};
        bool clear{true}; // false = load what is already in the attachments
        bool store_depth{false}; // true if a later pass loads or samples this depth
    };

    class Renderer {
    public:
        void create(Context *ctx);

        void destroy();

        void wait_idle() const;

        bool begin_frame(Window &window);

        // Ends rendering, submits and presents
        void end_frame();

        void begin_pass(RenderTarget &target, const PassOptions &options = {});

        void end_pass();

        [[nodiscard]] vk::CommandBuffer cmd() const { return frames_[frame_index_].command_buffer; }
        [[nodiscard]] std::uint32_t get_frame_index() const { return frame_index_; }

    private:
        struct FrameResource {
            vk::CommandPool command_pool;
            vk::CommandBuffer command_buffer;
            std::uint64_t timeline_value{0}; // value that signals this slot's last submit finished
        };

        void transition(vk::Image image, vk::ImageAspectFlags aspect,
                        vk::ImageLayout old_layout, vk::ImageLayout new_layout,
                        vk::PipelineStageFlags2 src_stage, vk::AccessFlags2 src_access,
                        vk::PipelineStageFlags2 dst_stage, vk::AccessFlags2 dst_access) const;

        void transition(Image &image, vk::ImageLayout new_layout) const;

        Context *context_{nullptr};
        std::array<FrameResource, frames_in_flight> frames_;
        std::uint32_t frame_index_{0};
        std::uint64_t timeline_counter_{0}; // last value handed out
        Window *target_window_{nullptr}; // current window for presentation, resets to null on end frame
        RenderTarget *active_target_{nullptr};
        AcquiredImage acquired_image_;
    };
}
