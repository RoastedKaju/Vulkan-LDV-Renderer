#pragma once

#include <vulkan/vulkan.hpp>
#include <vk_mem_alloc.hpp>

namespace kaju
{

    struct ImageData
    {
        std::vector<std::uint8_t> pixels;
        std::uint32_t width{0};
        std::uint32_t height{0};
        vk::DeviceSize size() const { return pixels.size(); }
        bool valid() const { return !pixels.empty(); }
    };

    struct ImageCreationStruct
    {
        vk::Extent2D extent{};
        vk::Format format{vk::Format::eR8G8B8A8Srgb};
        vk::ImageUsageFlags usage{vk::ImageUsageFlagBits::eSampled | vk::ImageUsageFlagBits::eTransferDst};
        vk::ImageAspectFlags aspect{vk::ImageAspectFlagBits::eColor};
        std::uint32_t mip_levels{1};
        vk::SampleCountFlagBits samples{vk::SampleCountFlagBits::e1};
    };

    namespace raii
    {
        class DeviceManager;

        class Image
        {
        public:
            Image(DeviceManager &device_manager, const ImageCreationStruct &creation);
            ~Image();

            Image(const Image &) = delete;
            Image &operator=(const Image &) = delete;

            void write(const ImageData &data);

            vk::Image get_image() const { return image_; }
            vk::ImageView get_view() const { return view_; }
            vk::Format get_format() const { return creation_.format; }
            vk::Extent2D get_extent() const { return creation_.extent; }

        private:
            void create();
            void destroy();

            DeviceManager *device_manager_{nullptr};
            ImageCreationStruct creation_{};

            vk::Image image_{nullptr};
            vk::ImageView view_{nullptr};
            vma::Allocation allocation_{nullptr};
        };
    } // namespace raii

    ImageData load_image_from_file(const char *file_path);

} // namespace kaju
