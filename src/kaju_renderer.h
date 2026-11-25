#pragma once

#include <vulkan/vulkan.hpp>

#include <kaju_config.h>

#include <array>
#include <cstdint>

namespace kaju
{
    namespace raii
    {
        class DeviceManager;
        class SurfaceManager;
        class Surface;
        class Pipeline;
        class Buffer;
        template <typename T>
        class UniformBuffer;

        class Renderer
        {
        public:
            explicit Renderer(DeviceManager &device_manager);
            ~Renderer();

            Renderer(const Renderer &) = delete;
            Renderer &operator=(const Renderer &) = delete;

            bool draw(Surface *surface, Pipeline *pipeline, Buffer *vert_buffer, Buffer *index_buffer,
                      UniformBuffer<UBOModelViewProjection> *ubo, UniformBuffer<UBOColor> *ubo_color);

        private:
            struct FrameSlot
            {
                vk::CommandPool pool;
                vk::CommandBuffer cmd;
                std::uint64_t timeline_value = 0;
            };

            void record(vk::CommandBuffer cmd,
                        Surface *surface, Pipeline *pipeline,
                        Buffer *vert_buffer, Buffer *index_buffer,
                        std::uint32_t image_index,
                        UniformBuffer<UBOModelViewProjection> *ubo,
                        UniformBuffer<UBOColor> *ubo_color);

            DeviceManager *device_manager_ = nullptr;

            std::array<FrameSlot, config::FRAMES_IN_FLIGHT> frame_slots_{};
            std::uint32_t frame_index_ = 0;
        };
    } // namespace raii

} // namespace kaju