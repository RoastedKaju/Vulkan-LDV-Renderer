cmake_minimum_required(VERSION 3.24)
project(Kaju VERSION 1.0 LANGUAGES C CXX)

# Find vulkan
find_package(Vulkan REQUIRED)

set(SDL_SHARED OFF CACHE BOOL "" FORCE)
set(SDL_STATIC ON CACHE BOOL "" FORCE)
set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
set(SDL_TESTS OFF CACHE BOOL "" FORCE)

add_subdirectory("external/sdl3")

add_subdirectory("external/volk")

add_library(VMA INTERFACE)
target_include_directories(VMA INTERFACE "external/vma/include")

add_executable(KajuEngine)

target_include_directories(KajuEngine PRIVATE "source")

set_target_properties(KajuEngine PROPERTIES
        CXX_STANDARD 20
        CXX_STANDARD_REQUIRED ON
        CXX_EXTENSIONS OFF
)

target_sources(KajuEngine PRIVATE
        "source/main.cpp"
        "source/vulcan.cpp"
)

target_compile_definitions(KajuEngine PRIVATE
        VMA_STATIC_VULKAN_FUNCTIONS=0
        VMA_DYNAMIC_VULKAN_FUNCTIONS=0
        VULKAN_HPP_DISPATCH_LOADER_DYNAMIC=1
)

# Linking
target_link_libraries(KajuEngine PRIVATE
        SDL3::SDL3-static
        volk
        VMA
        Vulkan::Headers
)