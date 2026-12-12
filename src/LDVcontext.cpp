#include "LDVcontext.hpp"

#include <GLFW/glfw3.h>

#include <print>

#include "LDVconfig.hpp"

namespace lets {
    namespace {
        VKAPI_ATTR vk::Bool32 VKAPI_CALL debug_callback(const vk::DebugUtilsMessageSeverityFlagBitsEXT severity,
                                                        vk::DebugUtilsMessageTypeFlagsEXT,
                                                        const vk::DebugUtilsMessengerCallbackDataEXT *data,
                                                        void *) {
            auto level = "warning";
            if (severity == vk::DebugUtilsMessageSeverityFlagBitsEXT::eError) {
                level = "error";
            }
            std::println(stderr, "[vulkan {}] {}", level, data->pMessage);
            return VK_FALSE;
        }
    }

    void Context::initialize() {
        init_glfw();
        load_vulkan();
        create_instance();
        if (validation_enabled) {
            create_debug_messenger();
        }
        create_capabilities();
        select_physical_device();
        create_device();
        create_timeline_semaphore();
        create_allocator();
        create_immediate_cmd();
        create_descriptor_manager();
    }

    void Context::shutdown() {
        destroy_descriptor_manager();
        destroy_immediate_cmd();
        destroy_allocator();
        destroy_timeline_semaphore();
        destroy_device();
        destroy_capabilities();
        destroy_debug_messenger();
        destroy_instance();
    }

    void Context::submit_immediate_cmd(const std::function<void(vk::CommandBuffer)> &record) const {
        device_.resetCommandPool(immediate_pool_);

        constexpr vk::CommandBufferBeginInfo begin_info{
            .flags = vk::CommandBufferUsageFlagBits::eOneTimeSubmit,
        };
        immediate_cmd_.begin(begin_info);
        record(immediate_cmd_);
        immediate_cmd_.end();

        const vk::CommandBufferSubmitInfo cmd_info{.commandBuffer = immediate_cmd_};
        const vk::SubmitInfo2 submit{
            .commandBufferInfoCount = 1,
            .pCommandBufferInfos = &cmd_info,
        };
        get_universal_queue().submit2(submit, immediate_fence_);

        static_cast<void>(device_.waitForFences(immediate_fence_, VK_TRUE, UINT64_MAX));
        device_.resetFences(immediate_fence_);
    }

    vk::SampleCountFlagBits Context::clamp_samples(vk::SampleCountFlagBits requested) const {
        const auto limits = physical_device_.getProperties().limits;
        const auto supported = limits.framebufferColorSampleCounts & limits.framebufferDepthSampleCounts;

        constexpr std::array candidates{
            vk::SampleCountFlagBits::e64, vk::SampleCountFlagBits::e32, vk::SampleCountFlagBits::e16,
            vk::SampleCountFlagBits::e8, vk::SampleCountFlagBits::e4, vk::SampleCountFlagBits::e2,
            vk::SampleCountFlagBits::e1,
        };
        for (const auto count: candidates) {
            if (static_cast<VkFlags>(count) <= static_cast<VkFlags>(requested) && (supported & count)) {
                return count;
            }
        }
        return vk::SampleCountFlagBits::e1;
    }

    void Context::load_vulkan() const {
        if (!loader_.success()) {
            throw std::runtime_error("Could not load the Vulkan loader. Is a Vulkan driver installed?");
        }

        const auto get_instance_proc_addr = loader_.getProcAddress<PFN_vkGetInstanceProcAddr>("vkGetInstanceProcAddr");
        VULKAN_HPP_DEFAULT_DISPATCHER.init(get_instance_proc_addr);
    }

    void Context::create_instance() {
        std::vector<const char *> instance_extensions = get_instance_exts();
        std::vector<const char *> layers;

        if (validation_enabled) {
            if (!layer_available("VK_LAYER_KHRONOS_validation")) {
                throw std::runtime_error("Validation was requested but is not installed.");
            }
            layers.push_back("VK_LAYER_KHRONOS_validation");
        }

        if (validation_enabled) {
            instance_extensions.push_back(VK_EXT_DEBUG_UTILS_EXTENSION_NAME);
        }

        vk::ApplicationInfo app_info{
            .pApplicationName = "LDV",
            .applicationVersion = 1,
            .pEngineName = "None",
            .engineVersion = 1,
            .apiVersion = VK_API_VERSION_1_3,
        };

        vk::InstanceCreateInfo info{.pApplicationInfo = &app_info};
        info.setPEnabledLayerNames(layers);
        info.setPEnabledExtensionNames(instance_extensions);

        instance_ = vk::createInstance(info);

        VULKAN_HPP_DEFAULT_DISPATCHER.init(instance_);
    }

    void Context::create_debug_messenger() {
        constexpr vk::DebugUtilsMessengerCreateInfoEXT info{
            .messageSeverity = vk::DebugUtilsMessageSeverityFlagBitsEXT::eWarning |
                               vk::DebugUtilsMessageSeverityFlagBitsEXT::eError,
            .messageType = vk::DebugUtilsMessageTypeFlagBitsEXT::eGeneral |
                           vk::DebugUtilsMessageTypeFlagBitsEXT::eValidation |
                           vk::DebugUtilsMessageTypeFlagBitsEXT::ePerformance,
            .pfnUserCallback = debug_callback,
        };

        debug_messenger_ = instance_.createDebugUtilsMessengerEXT(info);
    }

    void Context::create_capabilities() {
        VpCapabilitiesCreateInfo info{};
        info.apiVersion = VK_API_VERSION_1_3;
        info.flags = VP_PROFILE_CREATE_STATIC_BIT;
        info.pVulkanFunctions = nullptr;

        const VkResult result = vpCreateCapabilities(&info, nullptr, &capabilities_);
        if (result != VK_SUCCESS) {
            throw std::runtime_error("Failed to create the Vulkan Profiles capabilities object.");
        }
    }

    void Context::select_physical_device() {
        constexpr VpProfileProperties profile{
            .profileName = VP_LDV_PROFILE_NAME,
            .specVersion = VP_LDV_PROFILE_SPEC_VERSION,
        };

        const std::vector<vk::PhysicalDevice> devices = instance_.enumeratePhysicalDevices();
        if (devices.empty()) {
            throw std::runtime_error("No Vulkan-capable GPU found.");
        }

        vk::PhysicalDevice best;
        int best_score = 0;
        std::string rejected;

        for (vk::PhysicalDevice device: devices) {
            auto properties = device.getProperties();

            VkBool32 supported = VK_FALSE;
            const VkResult result = vpGetPhysicalDeviceProfileSupport(instance_, device, &profile, &supported);
            if (result != VK_SUCCESS || supported != VK_TRUE) {
                rejected += "\n  ";
                rejected += properties.deviceName.data();
                continue;
            }

            // Prefer a discrete GPU
            int score = 1;
            if (properties.deviceType == vk::PhysicalDeviceType::eDiscreteGpu) {
                score = 2;
            }
            if (score > best_score) {
                best = device;
                best_score = score;
            }
        }

        if (!best) {
            throw std::runtime_error("No GPU supports the profile. GPUs found:" + rejected);
        }

        physical_device_ = best;

        std::println("Using GPU: {}", physical_device_.getProperties().deviceName.data());
    }

    void Context::create_device() {
        const auto families = physical_device_.getQueueFamilyProperties();
        bool found = false;
        for (std::uint32_t i = 0; i < families.size(); ++i) {
            auto flags = families[i].queueFlags;
            const bool graphics_compute = flags & vk::QueueFlagBits::eGraphics && flags & vk::QueueFlagBits::eCompute;
            // in almost every desktop the graphics queue can also present so you can skip the GLFW here
            if (graphics_compute && glfwGetPhysicalDevicePresentationSupport(instance_, physical_device_, i) == GLFW_TRUE) {
                universal_queue_family_ = i;
                found = true;
                break;
            }
        }
        if (!found) {
            throw std::runtime_error("The GPU has no queue family with graphics + compute + present.");
        }

        float priority = 1.0f;
        vk::DeviceQueueCreateInfo queue_info{.queueFamilyIndex = universal_queue_family_};
        queue_info.setQueuePriorities(priority);

        vk::DeviceCreateInfo device_info{};
        device_info.setQueueCreateInfos(queue_info);

        constexpr VpProfileProperties profile{
            .profileName = VP_LDV_PROFILE_NAME,
            .specVersion = VP_LDV_PROFILE_SPEC_VERSION,
        };

        const VkDeviceCreateInfo c_device_info = device_info;
        VpDeviceCreateInfo vp_info{};
        vp_info.pCreateInfo = &c_device_info;
        vp_info.enabledFullProfileCount = 1;
        vp_info.pEnabledFullProfiles = &profile;

        VkDevice raw_device = VK_NULL_HANDLE;
        const VkResult result = vpCreateDevice(physical_device_, &vp_info, nullptr, &raw_device);
        if (result != VK_SUCCESS) {
            throw std::runtime_error("Failed to create the Vulkan device from the profile.");
        }
        device_ = vk::Device(raw_device);

        VULKAN_HPP_DEFAULT_DISPATCHER.init(device_);

        universal_queue_ = device_.getQueue(universal_queue_family_, 0);
    }

    void Context::create_timeline_semaphore() {
        vk::SemaphoreTypeCreateInfo type_info{
            .semaphoreType = vk::SemaphoreType::eTimeline,
            .initialValue = 0,
        };
        const vk::SemaphoreCreateInfo timeline_info{.pNext = &type_info};
        timeline_ = device_.createSemaphore(timeline_info);
    }

    void Context::create_allocator() {
        const vma::VulkanFunctions functions = vma::functionsFromDispatcher(VULKAN_HPP_DEFAULT_DISPATCHER);

        const vma::AllocatorCreateInfo info{
            .flags = vma::AllocatorCreateFlagBits::eBufferDeviceAddress,
            .physicalDevice = physical_device_,
            .device = device_,
            .pVulkanFunctions = &functions,
            .instance = instance_,
            .vulkanApiVersion = VK_API_VERSION_1_3,
        };
        allocator_ = vma::createAllocator(info);
    }

    void Context::create_immediate_cmd() {
        const vk::CommandPoolCreateInfo pool_info{
            .flags = vk::CommandPoolCreateFlagBits::eTransient,
            .queueFamilyIndex = get_universal_queue_family(),
        };

        immediate_pool_ = device_.createCommandPool(pool_info);

        const vk::CommandBufferAllocateInfo alloc_info{
            .commandPool = immediate_pool_,
            .level = vk::CommandBufferLevel::ePrimary,
            .commandBufferCount = 1,
        };
        immediate_cmd_ = device_.allocateCommandBuffers(alloc_info).front();

        immediate_fence_ = device_.createFence(vk::FenceCreateInfo{});
    }

    void Context::create_descriptor_manager() {
        descriptor_.create(this);
    }

    void Context::destroy_descriptor_manager() {
        descriptor_.destroy();
    }

    void Context::destroy_immediate_cmd() {
        if (immediate_fence_) {
            device_.destroyFence(immediate_fence_);
            immediate_fence_ = nullptr;
        }
        if (immediate_pool_) {
            device_.destroyCommandPool(immediate_pool_); // also frees the command buffer
            immediate_pool_ = nullptr;
            immediate_cmd_ = nullptr;
        }
    }

    void Context::destroy_allocator() {
        if (allocator_) {
            allocator_.destroy();
            allocator_ = nullptr;
        }
    }

    void Context::destroy_timeline_semaphore() {
        if (timeline_) {
            device_.destroySemaphore(timeline_);
            timeline_ = nullptr;
        }
    }

    void Context::destroy_device() {
        if (!device_) {
            device_.destroy();
            device_ = nullptr;
        }
    }

    void Context::destroy_capabilities() {
        if (!capabilities_) {
            vpDestroyCapabilities(capabilities_, nullptr);
            capabilities_ = VK_NULL_HANDLE;
        }
    }

    void Context::destroy_debug_messenger() {
        if (!debug_messenger_) {
            instance_.destroyDebugUtilsMessengerEXT(debug_messenger_, nullptr);
            debug_messenger_ = nullptr;
        }
    }

    void Context::destroy_instance() {
        if (!instance_) {
            instance_.destroy();
            instance_ = nullptr;
        }
    }

    bool Context::layer_available(const std::string &name) {
        const auto layers = vk::enumerateInstanceLayerProperties();
        for (auto layer: layers) {
            if (name == layer.layerName.data()) {
                return true;
            }
        }
        return false;
    }

    std::vector<const char *> Context::get_instance_exts() {
        std::uint32_t count = 0;
        const char **names = glfwGetRequiredInstanceExtensions(&count);
        return {names, names + count};
    }

    void Context::init_glfw() {
        if (!glfw_initialized) {
            glfwInit();
            glfwWindowHint(GLFW_CLIENT_API, GLFW_NO_API);
            glfwWindowHint(GLFW_RESIZABLE, GLFW_TRUE);
            glfw_initialized = true;
            std::println("GLFW initialized for the first time.");
        }
    }
}
