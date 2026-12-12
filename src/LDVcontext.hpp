#pragma once

#include "LDVdescriptor.hpp"

#include <vulkan/vulkan.hpp>
#include <profiles/vulkan_profiles.hpp>
#include <vk_mem_alloc.hpp>

#include <functional>

namespace lets {
    inline static bool glfw_initialized = false;

    class Context {
    public:
        Context() = default;

        ~Context() = default;

        void initialize();

        void shutdown();

        // Records commands into a throwaway command buffer, submits, and blocks until the GPU is done.
        void submit_immediate_cmd(const std::function<void(vk::CommandBuffer)> &record) const;

        [[nodiscard]] vk::SampleCountFlagBits clamp_samples(vk::SampleCountFlagBits requested) const;

        [[nodiscard]] vk::Instance get_instance() const { return instance_; }
        [[nodiscard]] vk::DebugUtilsMessengerEXT get_debug_messenger() const { return debug_messenger_; }
        [[nodiscard]] vk::PhysicalDevice get_physical_device() const { return physical_device_; }
        [[nodiscard]] vk::Device get_device() const { return device_; }
        [[nodiscard]] vk::Queue get_universal_queue() const { return universal_queue_; }
        [[nodiscard]] std::uint32_t get_universal_queue_family() const { return universal_queue_family_; }
        [[nodiscard]] vk::Semaphore get_timeline_semaphore() const { return timeline_; }
        [[nodiscard]] std::uint64_t get_timeline_value() const { return timeline_value_; }
        [[nodiscard]] vma::Allocator get_allocator() const { return allocator_; }
        [[nodiscard]] Descriptor &get_descriptor_manager() { return descriptor_; }

    private:
        void load_vulkan() const;

        void create_instance();

        void create_debug_messenger();

        void create_capabilities();

        void select_physical_device();

        void create_device();

        void create_timeline_semaphore();

        void create_allocator();

        void create_immediate_cmd();

        void create_descriptor_manager();

        void destroy_descriptor_manager();

        void destroy_immediate_cmd();

        void destroy_allocator();

        void destroy_timeline_semaphore();

        void destroy_device();

        void destroy_capabilities();

        void destroy_debug_messenger();

        void destroy_instance();

        static bool layer_available(const std::string &name);

        static std::vector<const char *> get_instance_exts();

        static void init_glfw();

        vk::detail::DynamicLoader loader_;
        vk::Instance instance_{nullptr};
        vk::DebugUtilsMessengerEXT debug_messenger_{nullptr};
        VpCapabilities capabilities_{VK_NULL_HANDLE};
        vk::PhysicalDevice physical_device_{nullptr};
        vk::Device device_{nullptr};
        vk::Queue universal_queue_{nullptr};
        std::uint32_t universal_queue_family_{0};
        vk::Semaphore timeline_;
        std::uint64_t timeline_value_{0};
        vma::Allocator allocator_{nullptr};
        vk::CommandPool immediate_pool_{nullptr};
        vk::CommandBuffer immediate_cmd_{nullptr};
        vk::Fence immediate_fence_{nullptr};
        Descriptor descriptor_{};
    };
}
