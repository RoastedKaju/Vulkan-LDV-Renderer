#pragma once

#include <kaju_config.h>

#include <vulkan/vulkan.hpp>
#include <vk_mem_alloc.hpp>

#include <string>
#include <array>
#include <vector>
#include <cstdint>

namespace kaju
{
    struct ContextDesc
    {
        std::vector<std::string> instance_layers;
        std::vector<std::string> instance_extensions;

        std::vector<std::string> device_extensions;
        config::DeviceFeatures device_features;

        // defaults come from config
        ContextDesc() : instance_layers(config::instance_layers.begin(), config::instance_layers.end()),
                        instance_extensions(config::instance_extensions.begin(), config::instance_extensions.end()),
                        device_extensions(config::device_extensions.begin(), config::device_extensions.end()),
                        device_features(config::device_features) {}
    };

    namespace raii
    {
        class DeviceManager
        {
        public:
            DeviceManager(const ContextDesc &desc);
            ~DeviceManager();

            DeviceManager(const DeviceManager &) = delete;
            DeviceManager &operator=(const DeviceManager &) = delete;

            std::uint64_t next_timeline_value();
            bool wait_timeline(std::uint64_t value, std::uint64_t timeout = UINT64_MAX);
            void wait_idle();

            vk::Instance get_instance() const { return instance_; }
            vk::PhysicalDevice get_physical_device() const { return physical_device_; }
            std::uint32_t get_universal_queue_family() const { return universal_queue_family_; }
            vk::Device get_device() const { return device_; }
            vk::Queue get_universal_queue() const { return universal_queue_; }
            vk::Semaphore get_timeline_semaphore() const { return timeline_semaphore_; }
            vma::Allocator get_allocator() const { return allocator_; }

        private:
            static bool get_required_inst_layers(const ContextDesc &desc, std::vector<const char *> &out_layers);
            static bool get_required_inst_extensions(const ContextDesc &desc, std::vector<const char *> &out_extensions);
            static vk::Semaphore create_timeline_semaphore(vk::Device device);
            static void destroy_timeline_semaphore(vk::Device device, vk::Semaphore semaphore);

            vk::Instance create_instance();
            vk::DebugUtilsMessengerEXT setup_debug_messenger();
            vk::PhysicalDevice pick_physical_device();
            vk::Device create_device();
            vma::Allocator create_allocator();
            void destroy_allocator();
            void destroy_device();
            void destroy_debug_messenger();
            void destroy_instance();

            ContextDesc desc_{};

            vk::Instance instance_{nullptr};
            vk::DebugUtilsMessengerEXT debug_messenger_{nullptr};
            vk::PhysicalDevice physical_device_{nullptr};
            std::uint32_t universal_queue_family_{0};
            vk::Device device_{nullptr};
            vk::Queue universal_queue_{nullptr};
            vk::Semaphore timeline_semaphore_{nullptr}; // universal timeline semaphore that hands out receipts to frame slots in renderer
            std::uint64_t timeline_counter_{0};
            vma::Allocator allocator_{nullptr};
        };

        class DescriptorManager
        {
        public:
            DescriptorManager(DeviceManager &device_manager);
            ~DescriptorManager();

            DescriptorManager(const DescriptorManager &) = delete;
            DescriptorManager &operator=(const DescriptorManager &) = delete;

            vk::DescriptorPool get_ubo_pool() const { return ubo_pool_; }
            vk::DescriptorSetLayout get_ubo_set_layout() const { return ubo_set_layout_; }

        private:
            void create_ubo_pool();
            void create_ubo_layout();
            void destroy_ubo_layout();
            void destroy_ubo_pool();

            DeviceManager *device_manager_;

            vk::DescriptorPool ubo_pool_{nullptr}; // for per frame slots, kept until the end of program
            vk::DescriptorSetLayout ubo_set_layout_{nullptr};
        };
    } // namespace raii

} // namespace kaju
