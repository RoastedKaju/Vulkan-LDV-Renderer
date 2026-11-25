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
    struct DeviceManagerCreationStruct
    {
        std::vector<std::string> instance_layers;
        std::vector<std::string> instance_extensions;

        std::vector<std::string> device_extensions;
        config::DeviceFeatures device_features;

        // defaults come from config
        DeviceManagerCreationStruct() : instance_layers(config::instance_layers.begin(), config::instance_layers.end()),
                                        instance_extensions(config::instance_extensions.begin(), config::instance_extensions.end()),
                                        device_extensions(config::device_extensions.begin(), config::device_extensions.end()),
                                        device_features(config::device_features) {}
    };

    namespace raii
    {
        class DescriptorManager;

        class DeviceManager
        {
        public:
            DeviceManager(const DeviceManagerCreationStruct &desc);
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
            DescriptorManager *get_descriptor_manager() const { return descriptor_manager_.get(); }

        private:
            static bool get_required_inst_layers(const DeviceManagerCreationStruct &creation, std::vector<const char *> &out_layers);
            static bool get_required_inst_extensions(const DeviceManagerCreationStruct &creation, std::vector<const char *> &out_extensions);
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

            DeviceManagerCreationStruct creation_{};

            vk::Instance instance_{nullptr};
            vk::DebugUtilsMessengerEXT debug_messenger_{nullptr};
            vk::PhysicalDevice physical_device_{nullptr};
            std::uint32_t universal_queue_family_{0};
            vk::Device device_{nullptr};
            vk::Queue universal_queue_{nullptr};
            vk::Semaphore timeline_semaphore_{nullptr}; // universal timeline semaphore that hands out receipts to frame slots in renderer
            std::uint64_t timeline_counter_{0};
            vma::Allocator allocator_{nullptr};
            std::unique_ptr<DescriptorManager> descriptor_manager_{nullptr};
        };

        /**
         * Descriptor set layout describes what resource exist in a descriptor set (binding 0 -> uniform buffer, binding 1 -> combinded image sampler)
         * Every set that is created from this layout must contain 1 uniform buffer and 1 combined sampler
         * The Descriptor set is the actual instance created from a layout.
         *
         * Pool is an allocator and its max sets limit the number of allocations a pool can have. Remeber sets not descriptors.
         * The size for pool size is the storage capacity of descriptors
         *
         * For a small application one pool is enough since pool doesn't care about the type or layout of descriptors.
         * But professional projects usually have this: frame pool, material pool, bindless pool and UI pool.
         * A Layout should represent a unique binding structure
         *
         * A descriptor set should usually point to a buffer not the other way around like in this project.
         * Use different bindings in the same set when resources are conceptually used together.
         * Use different sets when resources have different ownership/lifetimes.
         */
        class DescriptorManager
        {
        public:
            DescriptorManager(vk::Device device);
            ~DescriptorManager();

            DescriptorManager(const DescriptorManager &) = delete;
            DescriptorManager &operator=(const DescriptorManager &) = delete;

            vk::DescriptorPool get_pool() const { return pool_; }
            vk::DescriptorPoolSize get_uniform_pool_size() const { return uniform_pool_size_; }
            vk::DescriptorSetLayout get_uniform_set_layout() const { return uniform_layout_; }

        private:
            void create_pools();
            void create_layouts();
            void destroy_layouts();
            void destroy_pools();

            vk::Device device_;

            // regular pool, can hold UBO, SSBO and more
            vk::DescriptorPool pool_{nullptr};

            // uniform size and layout
            vk::DescriptorPoolSize uniform_pool_size_{vk::DescriptorType::eUniformBuffer, 1000};
            vk::DescriptorSetLayout uniform_layout_{};

            const std::uint32_t max_sets_per_pool_{1000};
        };

    } // namespace raii
} // namespace kaju
