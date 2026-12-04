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
        std::uint32_t mip_levels{1};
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

    struct SamplerCreationStruct
    {
        vk::Filter mag_filter{vk::Filter::eLinear};
        vk::Filter min_filter{vk::Filter::eLinear};
        vk::SamplerMipmapMode mipmap_mode{vk::SamplerMipmapMode::eLinear};
        vk::SamplerAddressMode address_mode{vk::SamplerAddressMode::eRepeat}; // used for U, V and W
        float max_anisotropy{1.0f};                                           // 1.0 = off; clamped to the device limit
        float min_lod{0.0f};
        float max_lod{vk::LodClampNone};                                  // use every mip level the image has
        vk::BorderColor border_color{vk::BorderColor::eFloatOpaqueBlack}; // only for eClampToBorder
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

            Image(Image &&other) noexcept;
            Image &operator=(Image &&other) noexcept;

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

        /**
         * A sampler is independent of any image. A handful (linear-repeat, linear-clamp, nearest) cover almost everything.
         * Mip levels: with max_lod = LodClampNone, a one-mip image just uses level 0. Nothing needs changing when you add mipmaps later.
         * Not covered yet: compareEnable (shadow-map samplers) and unnormalizedCoordinates are hardcoded off. Add fields when you need them.
         */
        class Sampler
        {
        public:
            Sampler(DeviceManager &device_manager, const SamplerCreationStruct &creation);
            ~Sampler();

            Sampler(const Sampler &) = delete;
            Sampler &operator=(const Sampler &) = delete;

            Sampler(Sampler &&other) noexcept;
            Sampler &operator=(Sampler &&other) noexcept;

            vk::Sampler get_sampler() const { return sampler_; }

        private:
            void create();
            void destroy();

            DeviceManager *device_manager_{nullptr};
            SamplerCreationStruct creation_{};

            vk::Sampler sampler_{nullptr};
        };
    } // namespace raii

    ImageData load_image_from_file(const char *file_path);

    std::uint32_t calculate_mip_levels(std::uint32_t width, std::uint32_t height);

} // namespace kaju
