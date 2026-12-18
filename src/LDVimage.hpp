#pragma once

#include <vulkan/vulkan.hpp>
#include <vk_mem_alloc.hpp>

namespace lets {
    class Context;

    // ==========================================
    // SAMPLER
    // ==========================================
    struct SamplerDesc {
        vk::Filter min_filter{vk::Filter::eLinear};
        vk::Filter mag_filter{vk::Filter::eLinear};
        vk::SamplerMipmapMode mipmap_mode{vk::SamplerMipmapMode::eLinear};
        vk::SamplerAddressMode address_mode{vk::SamplerAddressMode::eRepeat}; // used for U, V and W

        float max_anisotropy{1.0f}; // above 1 enables anisotropic filtering, clamped to the device limit
        float min_lod{0.0f};
        float max_lod{vk::LodClampNone}; // use the whole mip chain
        float lod_bias{0.0f};

        bool compare_enable{false}; // for shadow map sampling
        vk::CompareOp compare_op{vk::CompareOp::eLess};

        vk::BorderColor border_color{vk::BorderColor::eFloatOpaqueBlack}; // only used with eClampToBorder
    };

    class Sampler {
    public:
        void create(Context *ctx, const SamplerDesc &desc);

        void destroy();

        [[nodiscard]] vk::Sampler handle() const { return sampler_; }

    private:
        Context *context_{nullptr};
        vk::Sampler sampler_{nullptr};
    };

    // ==========================================
    // IMAGE
    // ==========================================

    /**
     * eTransferDst and eTransferSrc when mipped are added automatically
     * Use eR8G8B8A8Srgb for albedo and emissive textures, use eR8G8B8A8Unorm for raw values like normals, roughness and metallic
     */
    struct ImageDesc {
        vk::Extent2D extent{};
        vk::Format format{vk::Format::eUndefined};
        vk::ImageUsageFlags usage{};
        std::uint32_t mip_levels{1};
        vk::ImageAspectFlags aspect{vk::ImageAspectFlagBits::eColor};
        vk::SampleCountFlagBits samples{vk::SampleCountFlagBits::e1};
        std::uint32_t array_layers{1};
        vk::ImageCreateFlags flags{};
        vk::ImageViewType view_type{vk::ImageViewType::e2D};
    };

    class Image {
    public:
        Image() = default;

        Image(const Image &) = delete;

        Image &operator=(const Image &) = delete;

        Image(Image &&other) noexcept;

        Image &operator=(Image &&other) noexcept;

        void create(Context *ctx, const ImageDesc &desc);

        void destroy();

        void set_data(const void *data, vk::DeviceSize size);

        void set_layout(const vk::ImageLayout layout) { layout_ = layout; }

        [[nodiscard]] vk::Image handle() const { return image_; }
        [[nodiscard]] vk::ImageLayout layout() const { return layout_; }
        [[nodiscard]] vk::ImageView view() const { return view_; }
        [[nodiscard]] vk::Extent2D extent() const { return extent_; }
        [[nodiscard]] vk::Format format() const { return format_; }
        [[nodiscard]] std::uint32_t mip_levels() const { return mip_levels_; }
        [[nodiscard]] vk::ImageAspectFlags aspect() const { return aspect_; }

    private:
        Context *context_{nullptr};
        vk::Image image_{nullptr};
        vk::ImageLayout layout_{vk::ImageLayout::eUndefined};
        vma::Allocation allocation_{nullptr};
        vk::ImageView view_{nullptr};
        vk::Extent2D extent_{};
        vk::Format format_{vk::Format::eUndefined};
        std::uint32_t mip_levels_{1};
        vk::ImageAspectFlags aspect_{vk::ImageAspectFlagBits::eColor};
        vk::SampleCountFlagBits samples_{vk::SampleCountFlagBits::e1};
        std::uint32_t array_layers_{1};
        vk::ImageCreateFlags flags_{};
        vk::ImageViewType view_type_{vk::ImageViewType::e2D};
    };

    // ==========================================
    // RENDER TARGET
    // ==========================================

    struct RenderTargetDesc {
        bool swapchain{false}; // color 0 is the acquired swapchain image
        std::vector<vk::Format> color_formats; // owned color images (offscreen)
        vk::Format depth_format{vk::Format::eUndefined}; // eUndefined = no depth
        vk::Extent2D extent{}; // {0, 0} = follow the swapchain size
        vk::SampleCountFlagBits samples{vk::SampleCountFlagBits::e1};
    };

    class RenderTarget {
    public:
        static constexpr std::uint32_t max_colors = 8;

        void create(Context *ctx, const RenderTargetDesc &desc);

        void destroy();

        // Called by renderer::begin_pass
        void resize(vk::Extent2D extent);

        [[nodiscard]] bool follows_swapchain() const { return desc_.extent.width == 0; }
        [[nodiscard]] bool uses_swapchain() const { return desc_.swapchain; }
        [[nodiscard]] bool has_depth() const { return desc_.depth_format != vk::Format::eUndefined; }
        [[nodiscard]] vk::Format depth_format() const { return desc_.depth_format; }
        [[nodiscard]] vk::Extent2D extent() const { return extent_; }
        [[nodiscard]] std::span<Image> colors() { return colors_; }
        [[nodiscard]] std::span<Image> get_msaa_colors() { return msaa_colors_; }
        [[nodiscard]] std::uint32_t color_index(const std::size_t index) const { return color_indices_[index]; }
        [[nodiscard]] Image &depth() { return depth_; }
        [[nodiscard]] vk::SampleCountFlagBits samples() const { return desc_.samples; }

    private:
        void create_images(vk::Extent2D extent);

        void destroy_images();

        Context *context_{nullptr};
        RenderTargetDesc desc_{};
        vk::Extent2D extent_{};
        std::vector<Image> colors_; // single-sample color images / resolve destinations
        std::vector<Image> msaa_colors_; // multisampled rendering attachments
        std::vector<std::uint32_t> color_indices_;
        Image depth_{};
    };

    // ==========================================
    // DEFAULT IMAGE FALLBACKS
    // ==========================================

    /**
     *   slot                  value             format
     *   base color            white             sRGB
     *   emissive              black             sRGB
     *   metallic-roughness    white             UNORM
     *   occlusion             white             UNORM
     *   normal                flat (128,128,255) UNORM
     */
    class DefaultImages {
    public:
        void create(Context *ctx);

        void destroy();

        [[nodiscard]] std::uint32_t base_color() const { return white_srgb_.index; }
        [[nodiscard]] std::uint32_t emissive() const { return black_srgb_.index; }
        [[nodiscard]] std::uint32_t metallic_roughness() const { return white_linear_.index; }
        [[nodiscard]] std::uint32_t occlusion() const { return white_linear_.index; }
        [[nodiscard]] std::uint32_t normal() const { return flat_normal_.index; }

    private:
        struct Entry {
            Image image;
            std::uint32_t index{0};
        };

        void make(Entry &entry, vk::Format format, const std::array<std::uint8_t, 4> &rgba) const;

        void release(Entry &entry) const;

        Context *context_{nullptr};
        Entry white_srgb_; // base color
        Entry black_srgb_; // emissive
        Entry white_linear_; // metallic-roughness, occlusion
        Entry flat_normal_; // normal
    };

    // ==========================================
    // IMAGE LOADER
    // ==========================================

    /**
     * Raw image data, not Vulkan related
     * For now always RGBA, 4 bytes
     */
    struct ImageData {
        std::vector<std::uint8_t> pixels;
        std::uint32_t width{0};
        std::uint32_t height{0};
    };

    /**
     * Generic image-loading utility.
     * It is upto Vulkan image to use sRGB for color, emissive and linera for normal, metallic and occlusion.
     */
    ImageData load_image(const std::string &path);

    [[nodiscard]] constexpr std::uint32_t mip_levels(const std::uint32_t width, const std::uint32_t height) {
        return static_cast<std::uint32_t>(std::bit_width(std::max(width, height)));
    }
}
