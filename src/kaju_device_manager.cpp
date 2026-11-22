#include <kaju_device_manager.h>
#include <kaju_config.h>

#include <iostream>

namespace kaju
{
    static VKAPI_ATTR vk::Bool32 VKAPI_CALL debug_callback(vk::DebugUtilsMessageSeverityFlagBitsEXT severity,
                                                           vk::DebugUtilsMessageTypeFlagsEXT type,
                                                           const vk::DebugUtilsMessengerCallbackDataEXT *pCallbackData,
                                                           void *pUserData)
    {
        (void)pUserData;

        if (severity == vk::DebugUtilsMessageSeverityFlagBitsEXT::eWarning ||
            severity == vk::DebugUtilsMessageSeverityFlagBitsEXT::eError)
        {
            std::cerr << "Validation layer: type " << to_string(type) << " msg: " << pCallbackData->pMessage << std::endl;
        }

        return vk::False;
    }

    namespace raii
    {
        DeviceManager::DeviceManager(const ContextDesc &desc)
        {
            desc_ = desc;
            instance_ = create_instance();
            debug_messenger_ = setup_debug_messenger();
            physical_device_ = pick_physical_device();
            device_ = create_device();
            universal_queue_ = device_.getQueue(universal_queue_family_, 0);
            timeline_semaphore_ = create_timeline_semaphore(device_);
            timeline_counter_ = 0;
            allocator_ = create_allocator();
        }

        DeviceManager::~DeviceManager()
        {
            destroy_allocator();
            destroy_timeline_semaphore(device_, timeline_semaphore_);
            destroy_device();
            destroy_debug_messenger();
            destroy_instance();
        }

        // increment the GPU timeline semaphore
        std::uint64_t DeviceManager::next_timeline_value()
        {
            return ++timeline_counter_;
        }

        // blocks and waits the host CPU code until a specific timeline semaphore value is reached
        bool DeviceManager::wait_timeline(std::uint64_t value, std::uint64_t timeout)
        {
            vk::SemaphoreWaitInfo info{
                .semaphoreCount = 1,
                .pSemaphores = &timeline_semaphore_,
                .pValues = &value,
            };

            return device_.waitSemaphores(info, timeout) == vk::Result::eSuccess;
        }

        void DeviceManager::wait_idle()
        {
            device_.waitIdle();
        }

        bool DeviceManager::get_required_inst_layers(const ContextDesc &desc, std::vector<const char *> &out_layers)
        {
            // get all supported layers
            std::vector<vk::LayerProperties> supported_layers = vk::enumerateInstanceLayerProperties();

            for (const auto &required_layer : desc.instance_layers)
            {
                bool found = false;
                for (const auto &supported : supported_layers)
                {
                    if (std::strcmp(supported.layerName.data(), required_layer.c_str()) == 0)
                    {
                        found = true;
                        std::cout << "Adding layer: " << required_layer << '\n';
                        out_layers.push_back(required_layer.c_str());
                        break;
                    }
                }

                if (!found)
                {
                    std::cerr << "Required instance layer " << required_layer << " is not supported\n";
                    return false;
                }
            }

            return true;
        }

        bool DeviceManager::get_required_inst_extensions(const ContextDesc &desc, std::vector<const char *> &out_extensions)
        {
            std::vector<vk::ExtensionProperties> supported_exts = vk::enumerateInstanceExtensionProperties();

            for (const auto &required : desc.instance_extensions)
            {
                bool found = false;
                for (const auto &supported : supported_exts)
                {
                    if (std::strcmp(supported.extensionName.data(), required.c_str()) == 0)
                    {
                        found = true;
                        out_extensions.push_back(required.c_str());
                        std::cout << "Adding extension: " << required << '\n';
                        break;
                    }
                }

                if (!found)
                {
                    std::cerr << "Missing required extension " << required << '\n';
                    return false;
                }
            }

            return true;
        }

        vk::Semaphore DeviceManager::create_timeline_semaphore(vk::Device device)
        {
            vk::SemaphoreTypeCreateInfo create_info{
                .semaphoreType = vk::SemaphoreType::eTimeline,
                .initialValue = 0,
            };

            return device.createSemaphore({.pNext = &create_info});
        }

        void DeviceManager::destroy_timeline_semaphore(vk::Device device, vk::Semaphore semaphore)
        {
            if (!device)
            {
                return;
            }

            device.destroySemaphore(semaphore);
        }

        vk::Instance DeviceManager::create_instance()
        {
            // loader
            VULKAN_HPP_DEFAULT_DISPATCHER.init();

            // get required instance layers
            std::vector<const char *> inst_layers;
            if (!get_required_inst_layers(desc_, inst_layers))
            {
                return nullptr;
            }

            // get required instance extensions
            std::vector<const char *> inst_extensions;
            if (!get_required_inst_extensions(desc_, inst_extensions))
            {
                return nullptr;
            }

            vk::ApplicationInfo app_info{
                .pApplicationName = "Kaju Application",
                .applicationVersion = VK_MAKE_VERSION(1, 0, 0),
                .pEngineName = "No Engine",
                .engineVersion = VK_MAKE_VERSION(1, 0, 0),
                .apiVersion = vk::ApiVersion14,
            };

            vk::InstanceCreateInfo create_info{
                .pApplicationInfo = &app_info,
                .enabledLayerCount = (std::uint32_t)inst_layers.size(),
                .ppEnabledLayerNames = inst_layers.data(),
                .enabledExtensionCount = (std::uint32_t)inst_extensions.size(),
                .ppEnabledExtensionNames = inst_extensions.data(),
            };

            vk::Instance instance;
            vk::Result res = vk::createInstance(&create_info, nullptr, &instance);
            if (res != vk::Result::eSuccess)
            {
                std::cerr << "Failed to ceate instance\n";
                return nullptr;
            }

            VULKAN_HPP_DEFAULT_DISPATCHER.init(instance);

            std::cout << "Instance created\n";
            return instance;
        }

        vk::DebugUtilsMessengerEXT DeviceManager::setup_debug_messenger()
        {
            vk::DebugUtilsMessageSeverityFlagsEXT severity_flags(vk::DebugUtilsMessageSeverityFlagBitsEXT::eWarning |
                                                                 vk::DebugUtilsMessageSeverityFlagBitsEXT::eError);
            vk::DebugUtilsMessageTypeFlagsEXT message_type_flags(vk::DebugUtilsMessageTypeFlagBitsEXT::eGeneral |
                                                                 vk::DebugUtilsMessageTypeFlagBitsEXT::ePerformance |
                                                                 vk::DebugUtilsMessageTypeFlagBitsEXT::eValidation);
            vk::DebugUtilsMessengerCreateInfoEXT create_info{
                .messageSeverity = severity_flags,
                .messageType = message_type_flags,
                .pfnUserCallback = &debug_callback,
            };

            vk::DebugUtilsMessengerEXT debug_messenger = instance_.createDebugUtilsMessengerEXT(create_info);

            std::cout << "Debug messenger created\n";
            return debug_messenger;
        }

        vk::PhysicalDevice DeviceManager::pick_physical_device()
        {
            // list all graphics cards
            auto physical_devices = instance_.enumeratePhysicalDevices();
            if (physical_devices.empty())
            {
                std::cerr << "Failed to find GPUs with vulkan support\n";
                return nullptr;
            }

            for (auto physical_device : physical_devices)
            {
                bool supports_version = physical_device.getProperties().apiVersion >= vk::ApiVersion13;

                // check for queue families
                auto queue_families = physical_device.getQueueFamilyProperties();
                bool supports_required_families = false;
                for (const auto &queue_family : queue_families)
                {
                    const auto required_families = vk::QueueFlagBits::eGraphics | vk::QueueFlagBits::eCompute;
                    if (queue_family.queueFlags & required_families)
                    {
                        supports_required_families = true;
                        break;
                    }
                }

                // check if all required physical device extensions are available
                auto device_exts = physical_device.enumerateDeviceExtensionProperties();
                bool supports_exts = true;
                for (const auto &required_ext : desc_.device_extensions)
                {
                    bool found = false;
                    for (const auto &device_ext : device_exts)
                    {
                        if (std::strcmp(device_ext.extensionName.data(), required_ext.c_str()) == 0)
                        {
                            found = true;
                            break;
                        }
                    }
                    if (!found)
                    {
                        supports_exts = false;
                        break;
                    }
                }

                // check if physical device supports the required features
                auto features = physical_device.template getFeatures2<vk::PhysicalDeviceFeatures2,
                                                                      vk::PhysicalDeviceVulkan11Features,
                                                                      vk::PhysicalDeviceVulkan12Features,
                                                                      vk::PhysicalDeviceVulkan13Features,
                                                                      // allows us to change cull mode, depth test without building new pipelines
                                                                      vk::PhysicalDeviceExtendedDynamicStateFeaturesEXT>();

                bool shader_draw = features.template get<vk::PhysicalDeviceVulkan11Features>().shaderDrawParameters;
                bool timeline_semaphore = features.template get<vk::PhysicalDeviceVulkan12Features>().timelineSemaphore;
                bool dynamic_rendering = features.template get<vk::PhysicalDeviceVulkan13Features>().dynamicRendering;
                bool synchronization2 = features.template get<vk::PhysicalDeviceVulkan13Features>().synchronization2;
                bool extended_dynamic_state = features.template get<vk::PhysicalDeviceExtendedDynamicStateFeaturesEXT>().extendedDynamicState;

                bool supports_features = (!desc_.device_features.shader_draw_parameters || shader_draw) &&
                                         (!desc_.device_features.timeline_semaphore || timeline_semaphore) &&
                                         (!desc_.device_features.dynamic_rendering || dynamic_rendering) &&
                                         (!desc_.device_features.synchronization2 || synchronization2) &&
                                         (!desc_.device_features.extended_dynamic_state || extended_dynamic_state);

                // final validation check
                if (supports_version && supports_required_families && supports_exts && supports_features)
                {
                    for (const auto &ext : desc_.device_extensions)
                    {
                        std::cout << "Adding device extension: " << ext << '\n';
                    }
                    std::cout << "Selected GPU: " << physical_device.getProperties().deviceName.data() << '\n';
                    return physical_device;
                }
            }

            std::cerr << "Failed to find a suitable GPU meeting all requirements and features\n";
            return nullptr;
        }

        vk::Device DeviceManager::create_device()
        {
            // get graphics queue family
            auto families = physical_device_.getQueueFamilyProperties();
            for (uint32_t i = 0; i < families.size(); ++i)
            {
                if (families[i].queueFlags & vk::QueueFlagBits::eGraphics)
                {
                    universal_queue_family_ = i;
                }
            }

            float priority = 1.0f;
            vk::DeviceQueueCreateInfo queue_info{
                .queueFamilyIndex = universal_queue_family_,
                .queueCount = 1,
                .pQueuePriorities = &priority,
            };

            // feature chain
            vk::PhysicalDeviceExtendedDynamicStateFeaturesEXT extended_dynamic_state_features{
                .extendedDynamicState = desc_.device_features.extended_dynamic_state,
            };

            vk::PhysicalDeviceVulkan13Features features13{
                .pNext = &extended_dynamic_state_features,
                .synchronization2 = desc_.device_features.synchronization2,
                .dynamicRendering = desc_.device_features.dynamic_rendering,
            };

            vk::PhysicalDeviceVulkan12Features features12{
                .pNext = &features13,
                .timelineSemaphore = desc_.device_features.timeline_semaphore,
            };

            vk::PhysicalDeviceVulkan11Features features11{
                .pNext = &features12,
                .shaderDrawParameters = desc_.device_features.shader_draw_parameters,
            };

            vk::PhysicalDeviceFeatures2 features2{
                .pNext = &features11,
            };

            vk::DeviceCreateInfo device_info{
                .pNext = &features2,
                .queueCreateInfoCount = 1,
                .pQueueCreateInfos = &queue_info,
                .enabledExtensionCount = (std::uint32_t)config::device_extensions.size(),
                .ppEnabledExtensionNames = config::device_extensions.data(),
            };

            auto device = physical_device_.createDevice(device_info);
            if (!device)
            {
                std::cerr << "Failed to create logical device\n";
                return nullptr;
            }

            VULKAN_HPP_DEFAULT_DISPATCHER.init(device);

            std::cout << "Logical device created\n";
            return device;
        }

        vma::Allocator DeviceManager::create_allocator()
        {
            // get function pointers from HPP dispatcher
            const vma::VulkanFunctions functions = vma::functionsFromDispatcher(VULKAN_HPP_DEFAULT_DISPATCHER);

            vma::AllocatorCreateInfo create_info{
                .physicalDevice = physical_device_,
                .device = device_,
                .pVulkanFunctions = &functions,
                .instance = instance_,
                .vulkanApiVersion = VK_API_VERSION_1_3,
            };

            vma::Allocator allocator = vma::createAllocator(create_info);
            if (!allocator)
            {
                std::cerr << "Failed to create allocator\n";
                return nullptr;
            }

            std::cout << "Allocator created\n";
            return allocator;
        }

        void DeviceManager::destroy_allocator()
        {
            if (allocator_)
            {
                allocator_.destroy();
                allocator_ = nullptr;
                std::cout << "Allocator destroyed\n";
            }
        }

        void DeviceManager::destroy_device()
        {
            if (device_)
            {
                device_.destroy();
                device_ = nullptr;
                std::cout << "Device destroyed\n";
            }
        }

        void DeviceManager::destroy_debug_messenger()
        {
            if (debug_messenger_)
            {
                instance_.destroyDebugUtilsMessengerEXT(debug_messenger_);
                debug_messenger_ = nullptr;
                std::cout << "Debug messenger destroyed\n";
            }
        }

        void DeviceManager::destroy_instance()
        {
            if (instance_)
            {
                instance_.destroy();
                instance_ = nullptr;
                std::cout << "Instance destroyed\n";
            }
        }

        DescriptorManager::DescriptorManager(DeviceManager &device_manager)
        {
            device_manager_ = &device_manager;

            create_ubo_pool();
            create_ubo_layout();
        }

        DescriptorManager::~DescriptorManager()
        {
            destroy_ubo_layout();
            destroy_ubo_pool();
        }

        void DescriptorManager::create_ubo_pool()
        {
            const auto device = device_manager_->get_device();

            vk::DescriptorPoolSize pool_size{
                .type = vk::DescriptorType::eUniformBuffer,
                .descriptorCount = config::FRAMES_IN_FLIGHT,
            };
            vk::DescriptorPoolCreateInfo create_info{
                .flags = vk::DescriptorPoolCreateFlagBits::eFreeDescriptorSet,
                .maxSets = config::FRAMES_IN_FLIGHT,
                .poolSizeCount = 1,
                .pPoolSizes = &pool_size,
            };

            ubo_pool_ = device.createDescriptorPool(create_info);
            if (ubo_pool_)
            {
                std::cout << "UBO descriptor pool created\n";
            }
            else
            {
                std::cerr << "Failed to create UBO descriptor pool\n";
            }
        }

        void DescriptorManager::create_ubo_layout()
        {
            const auto device = device_manager_->get_device();

            const vk::DescriptorSetLayoutBinding desc_set_layout_binding = {
                .binding = 0,
                .descriptorType = vk::DescriptorType::eUniformBuffer,
                .descriptorCount = 1,
                .stageFlags = vk::ShaderStageFlagBits::eVertex,
            };

            vk::DescriptorSetLayoutCreateInfo create_info{
                .bindingCount = 1,
                .pBindings = &desc_set_layout_binding,
            };

            ubo_set_layout_ = device.createDescriptorSetLayout(create_info);
        }

        void DescriptorManager::destroy_ubo_layout()
        {
            const auto device = device_manager_->get_device();

            if (ubo_set_layout_)
            {
                device.destroyDescriptorSetLayout(ubo_set_layout_);
            }
        }

        void DescriptorManager::destroy_ubo_pool()
        {
            const auto device = device_manager_->get_device();

            if (ubo_pool_)
            {
                device.destroyDescriptorPool(ubo_pool_);
                ubo_pool_ = nullptr;
                std::cout << "UBO descriptor pool destroyed\n";
            }
        }

    } // namespace raii

} // namespace kaju