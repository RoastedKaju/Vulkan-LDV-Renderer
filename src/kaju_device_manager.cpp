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
        DeviceManager::DeviceManager(const DeviceManagerCreationStruct &creation)
        {
            creation_ = creation;

            load_vulkan();
            instance_ = create_instance();
            debug_messenger_ = setup_debug_messenger();
            create_capabilities();
            physical_device_ = pick_physical_device();
            device_ = create_device();
            universal_queue_ = device_.getQueue(universal_queue_family_, 0);
            timeline_semaphore_ = create_timeline_semaphore(device_);
            timeline_counter_ = 0;
            allocator_ = create_allocator();
            descriptor_manager_ = std::make_unique<DescriptorManager>(device_);
        }

        DeviceManager::~DeviceManager()
        {
            descriptor_manager_.reset();
            destroy_allocator();
            destroy_timeline_semaphore(device_, timeline_semaphore_);
            destroy_device();
            destroy_capabilities();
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

        bool DeviceManager::get_required_inst_layers(const DeviceManagerCreationStruct &creation, std::vector<const char *> &out_layers)
        {
            // get all supported layers
            std::vector<vk::LayerProperties> supported_layers = vk::enumerateInstanceLayerProperties();

            for (const auto &required_layer : creation.instance_layers)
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

        bool DeviceManager::get_required_inst_extensions(const DeviceManagerCreationStruct &creation, std::vector<const char *> &out_extensions)
        {
            std::vector<vk::ExtensionProperties> supported_exts = vk::enumerateInstanceExtensionProperties();

            for (const auto &required : creation.instance_extensions)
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

        void DeviceManager::load_vulkan()
        {
            if (!loader_.success())
            {
                std::cerr << "orc: could not load the Vulkan loader. Is a Vulkan driver installed?\n";
                return;
            }

            const auto get_instance_proc_addr = loader_.getProcAddress<PFN_vkGetInstanceProcAddr>("vkGetInstanceProcAddr");
            VULKAN_HPP_DEFAULT_DISPATCHER.init(get_instance_proc_addr);
        }

        vk::Instance DeviceManager::create_instance()
        {
            // get required instance layers
            std::vector<const char *> inst_layers;
            if (!get_required_inst_layers(creation_, inst_layers))
            {
                return nullptr;
            }

            // get required instance extensions
            std::vector<const char *> inst_extensions;
            if (!get_required_inst_extensions(creation_, inst_extensions))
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

        void DeviceManager::create_capabilities()
        {
            VpCapabilitiesCreateInfo info{};
            info.apiVersion = VK_API_VERSION_1_3;
            info.flags = VP_PROFILE_CREATE_STATIC_BIT;
            info.pVulkanFunctions = nullptr;

            const VkResult result = vpCreateCapabilities(&info, nullptr, &capabilities_);
            if (result != VK_SUCCESS)
            {
                throw std::runtime_error("failed to create the Vulkan Profiles capabilities object.");
            }
        }

        vk::PhysicalDevice DeviceManager::pick_physical_device()
        {
            constexpr VpProfileProperties profile{
                .profileName = VP_KAJU_PROFILE_NAME,
                .specVersion = VP_KAJU_PROFILE_SPEC_VERSION,
            };

            const std::vector<vk::PhysicalDevice> devices = instance_.enumeratePhysicalDevices();
            if (devices.empty())
            {
                std::cerr << "No Vulkan capable GPU found\n";
                return nullptr;
            }

            vk::PhysicalDevice best;
            int best_score = 0;
            std::string rejected;

            for (const auto &device : devices)
            {
                auto properties = device.getProperties();

                VkBool32 supported = VK_FALSE;
                const VkResult result = vpGetPhysicalDeviceProfileSupport(instance_, device, &profile, &supported);
                if (result != VK_SUCCESS || supported != VK_TRUE)
                {
                    rejected += "\n  ";
                    rejected += properties.deviceName.data();
                    continue;
                }

                // prefer a discrete GPU
                int score = 1;
                if (properties.deviceType == vk::PhysicalDeviceType::eDiscreteGpu)
                {
                    score = 2;
                }
                if (score > best_score)
                {
                    best = device;
                    best_score = score;
                }
            }

            if (best == nullptr)
            {
                std::cerr << "Failed to find a suitable GPU meeting all requirements and features\n";
                return nullptr;
            }

            std::cout << "Selected GPU: " << best.getProperties().deviceName.data() << "\n";
            return best;
        }

        vk::Device DeviceManager::create_device()
        {
            const auto families = physical_device_.getQueueFamilyProperties();
            for (std::uint32_t i = 0; i < families.size(); ++i)
            {
                auto flags = families[i].queueFlags;
                if (flags & vk::QueueFlagBits::eGraphics && flags & vk::QueueFlagBits::eCompute)
                {
                    universal_queue_family_ = i;
                    break;
                }
            }

            float priority = 1.0f;
            vk::DeviceQueueCreateInfo queue_info{.queueFamilyIndex = universal_queue_family_};
            queue_info.setQueuePriorities(priority);

            vk::DeviceCreateInfo device_info{};
            device_info.setQueueCreateInfos(queue_info);

            constexpr VpProfileProperties profile{
                .profileName = VP_KAJU_PROFILE_NAME,
                .specVersion = VP_KAJU_PROFILE_SPEC_VERSION,
            };

            const VkDeviceCreateInfo c_device_info = device_info;
            VpDeviceCreateInfo vp_info{};
            vp_info.pCreateInfo = &c_device_info;
            vp_info.enabledFullProfileCount = 1;
            vp_info.pEnabledFullProfiles = &profile;

            VkDevice raw_device = VK_NULL_HANDLE;
            const VkResult result = vpCreateDevice(physical_device_, &vp_info, nullptr, &raw_device);
            if (result != VK_SUCCESS)
            {
                std::cerr << "";
                return nullptr;
            }

            auto device = vk::Device(raw_device);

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

        void DeviceManager::destroy_capabilities()
        {
            if (capabilities_ != VK_NULL_HANDLE)
            {
                vpDestroyCapabilities(capabilities_, nullptr);
                capabilities_ = VK_NULL_HANDLE;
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

        DescriptorManager::DescriptorManager(vk::Device device)
        {
            device_ = device;

            // pool sizes
            pool_sizes_ = {
                {vk::DescriptorType::eUniformBuffer, frame_max_sets_},
                {vk::DescriptorType::eCombinedImageSampler, image_max_sets_},
            };

            vk::DescriptorPoolCreateInfo pool_info{
                .maxSets = frame_max_sets_ + image_max_sets_,
                .poolSizeCount = (std::uint32_t)pool_sizes_.size(),
                .pPoolSizes = pool_sizes_.data(),
            };

            pool_ = device_.createDescriptorPool(pool_info);

            // frame layout, binding 0, set 0 (the set number is derived from the order in the pipeline layout)
            std::array<vk::DescriptorSetLayoutBinding, 1> bindings{};

            bindings[0].binding = 0; // MVP
            bindings[0].descriptorType = vk::DescriptorType::eUniformBuffer;
            bindings[0].descriptorCount = 1;
            bindings[0].stageFlags = vk::ShaderStageFlagBits::eVertex;

            // bindings[1].binding = 1; // Color
            // bindings[1].descriptorType = vk::DescriptorType::eUniformBufferDynamic;
            // bindings[1].descriptorCount = 1;
            // bindings[1].stageFlags = vk::ShaderStageFlagBits::eFragment;

            vk::DescriptorSetLayoutCreateInfo frame_layout_info{
                .bindingCount = (std::uint32_t)bindings.size(),
                .pBindings = bindings.data(),
            };

            frame_layout_ = device_.createDescriptorSetLayout(frame_layout_info);

            // image layout, binding 0, set 1
            vk::DescriptorSetLayoutBinding image_binding{
                .binding = 0,
                .descriptorType = vk::DescriptorType::eCombinedImageSampler,
                .descriptorCount = 1,
                .stageFlags = vk::ShaderStageFlagBits::eFragment,
            };

            vk::DescriptorSetLayoutCreateInfo image_layout_info{
                .bindingCount = 1,
                .pBindings = &image_binding,
            };

            image_layout_ = device_.createDescriptorSetLayout(image_layout_info);

            // frame allocated sets
            std::vector<vk::DescriptorSetLayout> frame_layouts(frame_max_sets_, frame_layout_);

            vk::DescriptorSetAllocateInfo frame_alloc_info{
                .descriptorPool = pool_,
                .descriptorSetCount = frame_max_sets_,
                .pSetLayouts = frame_layouts.data(),
            };

            frame_sets_ = device_.allocateDescriptorSets(frame_alloc_info);

            create_bindless();
        }

        DescriptorManager::~DescriptorManager()
        {
            destroy_bindless();

            if (pool_)
            {
                device_.destroyDescriptorPool(pool_);
                pool_ = nullptr;
            }

            if (frame_layout_)
            {
                device_.destroyDescriptorSetLayout(frame_layout_);
                frame_layout_ = nullptr;
            }

            if (image_layout_)
            {
                device_.destroyDescriptorSetLayout(image_layout_);
                image_layout_ = nullptr;
            }
        }

        vk::DescriptorSet DescriptorManager::allocate_image_set()
        {
            vk::DescriptorSetAllocateInfo alloc_info{
                .descriptorPool = pool_,
                .descriptorSetCount = 1,
                .pSetLayouts = &image_layout_,
            };

            return device_.allocateDescriptorSets(alloc_info).front();
        }

        void DescriptorManager::write_image_set(vk::DescriptorSet set, uint32_t binding,
                                                vk::ImageView view, vk::Sampler sampler,
                                                vk::ImageLayout layout, uint32_t index) const
        {
            vk::DescriptorImageInfo info{sampler, view, layout};

            vk::WriteDescriptorSet w{};
            w.dstSet = set;
            w.dstBinding = binding;
            w.descriptorType = vk::DescriptorType::eCombinedImageSampler;
            w.descriptorCount = 1;
            w.pImageInfo = &info;
            w.dstArrayElement = index;

            device_.updateDescriptorSets(w, {});
        }

        vk::DescriptorSet DescriptorManager::frame_set(uint32_t frame_index) const
        {
            return frame_sets_[frame_index];
        }

        void DescriptorManager::create_bindless()
        {
            vk::DescriptorSetLayoutBinding bindless_binding = {
                .binding = 0,
                .descriptorType = vk::DescriptorType::eCombinedImageSampler,
                .descriptorCount = 4096, // table capacity
                .stageFlags = vk::ShaderStageFlagBits::eFragment,
                .pImmutableSamplers = nullptr,
            };

            vk::DescriptorBindingFlags binding_flags = vk::DescriptorBindingFlagBits::ePartiallyBound | vk::DescriptorBindingFlagBits::eUpdateAfterBind;

            vk::DescriptorSetLayoutBindingFlagsCreateInfo binding_flags_info{
                .bindingCount = 1,
                .pBindingFlags = &binding_flags,
            };

            vk::DescriptorSetLayoutCreateInfo layout_info{
                .pNext = &binding_flags_info,
                .flags = vk::DescriptorSetLayoutCreateFlagBits::eUpdateAfterBindPool,
                .bindingCount = 1,
                .pBindings = &bindless_binding,
            };

            bindless_layout_ = device_.createDescriptorSetLayout(layout_info);

            // creating pool
            vk::DescriptorPoolSize pool_size{
                .type = vk::DescriptorType::eCombinedImageSampler,
                .descriptorCount = 4096,
            };

            vk::DescriptorPoolCreateInfo pool_info{
                .flags = vk::DescriptorPoolCreateFlagBits::eUpdateAfterBind,
                .maxSets = 1,
                .poolSizeCount = 1,
                .pPoolSizes = &pool_size,
            };

            bindless_pool_ = device_.createDescriptorPool(pool_info);

            // allocate descriptor set
            vk::DescriptorSetAllocateInfo alloc_info{
                .descriptorPool = bindless_pool_,
                .descriptorSetCount = 1,
                .pSetLayouts = &bindless_layout_,
            };

            bindless_set_ = device_.allocateDescriptorSets(alloc_info).front();

            std::cout << "Bindless textures pool created\n";
        }

        void DescriptorManager::destroy_bindless()
        {
            if (bindless_pool_)
            {
                device_.destroyDescriptorPool(bindless_pool_);
                bindless_pool_ = nullptr;
            }

            if (bindless_layout_)
            {
                device_.destroyDescriptorSetLayout(bindless_layout_);
            }

            std::cout << "Bindless pool and layout destroyed\n";
        }

    } // namespace raii
} // namespace kaju