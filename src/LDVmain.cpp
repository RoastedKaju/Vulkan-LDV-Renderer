#include <vulkan/vulkan.hpp>
VULKAN_HPP_DEFAULT_DISPATCH_LOADER_DYNAMIC_STORAGE

#define GLFW_INCLUDE_VULKAN
#include <GLFW/glfw3.h>

#define VMA_IMPLEMENTATION
#include <vk_mem_alloc.hpp>

#define STB_IMAGE_IMPLEMENTATION
#include <stb_image.h>

#define CGLTF_IMPLEMENTATION
#include <cgltf.h>

#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <print>

#include "samples/LDVtriangle.hpp"
#include "samples/LDVquad.hpp"
#include "samples/LDVdepth.hpp"
#include "samples/LDVoffscreen.hpp"
#include "samples/LDVsponza.hpp"

// TODO: in dynamic rendering attachment for MSAA use .storeOp = vk::AttachmentStoreOp::eDontCare as we already marked it transient in render target
// TODO: find a better way instead of adding a flag for swapchain in Render Targets, also make it directly work with MSAA
// TODO: display image onto imgui object
// TODO: lighting
// TODO: add the remaining attributes in GLTF loader and assign them correct formats in image, so we can start on PBR
// TODO: handle empty textures by creating base colors, also handle color factors in loaded meshes
// TODO: promote material library to be global not just dependent on a single scene
// TODO: fix other examples to work with current mesh setup

int main() {
    // lets::samples::sponza_sample();
    // return EXIT_SUCCESS;

    std::print("1. Triangle\n"
        "2. Quad\n"
        "3. Depth\n"
        "4. Offscreen\n"
        "5. Sponza\n"
        "Select a sample: ");
    std::fflush(stdout);

    int choice = 0;
    std::cin >> choice;

    switch (choice) {
        case 1: lets::samples::triangle_sample();
            break;
        case 2: lets::samples::quad_sample();
            break;
        // case 3: lets::samples::depth_sample();
            break;
        // case 4: lets::samples::offscreen_sample();
            break;
        case 5: lets::samples::sponza_sample();
            break;
        default:
            std::println(stderr, "Invalid choice: {}", choice);
            return EXIT_FAILURE;
    }

    return EXIT_SUCCESS;
}
