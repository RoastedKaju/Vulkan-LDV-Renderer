cmake_minimum_required(VERSION 3.24)

project(LetsDoVulkan LANGUAGES C CXX)

include(FetchContent)

# find vulkan
find_package(Vulkan REQUIRED)

# GLFW
set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "Build the GLFW example programs" FORCE)
set(GLFW_BUILD_TESTS OFF CACHE BOOL "Build the GLFW test programs" FORCE)
set(GLFW_BUILD_DOCS OFF CACHE BOOL "Build the GLFW documentation" FORCE)
set(GLFW_INSTALL OFF CACHE BOOL "Generate installation target" FORCE)

FetchContent_Declare(
    GLFW
    URL https://github.com/glfw/glfw/releases/download/3.5.1/glfw-3.5.1.zip
    URL_HASH SHA256=ea79bc5feffc254c87291980c2d0bce9acebb68c4983b79f961dcd2cb8a611a0
)
FetchContent_MakeAvailable(GLFW)

# VMA
FetchContent_Declare(
    VMAHPP
    URL https://github.com/YaaZ/VulkanMemoryAllocator-Hpp/releases/download/v3.5.0+1/VulkanMemoryAllocator-Hpp-3.5.0.tar.gz
    URL_HASH SHA256=b8d8d00e9575a6ce8c217bb6857bacf391212cae21f2c22695beb9609f2ef4a0
)
FetchContent_MakeAvailable(VMAHPP)

# GLM
FetchContent_Declare(
    GLM
    URL https://github.com/g-truc/glm/releases/download/1.0.3/glm-1.0.3.7z
    URL_HASH SHA256=df9c59d70d39dfc00903339a2841d46551b88fa55a03e53459c261efc99042f4
)
FetchContent_MakeAvailable(GLM)

# STB
add_subdirectory("vendor/stb")

add_executable(${PROJECT_NAME})

target_sources(${PROJECT_NAME} PRIVATE
    "src/main.cpp"
    "src/vulcan.cpp"

    "src/kaju_config.h"

    "src/kaju_device_manager.cpp"
    "src/kaju_device_manager.h"

    "src/kaju_surface.cpp"
    "src/kaju_surface.h"

    "src/kaju_pipeline.cpp"
    "src/kaju_pipeline.h"

    "src/kaju_renderer.cpp"
    "src/kaju_renderer.h"

    "src/kaju_buffer.cpp"
    "src/kaju_buffer.h"

    "src/kaju_image.cpp"
    "src/kaju_image.h"
)

target_include_directories(${PROJECT_NAME} PRIVATE "src")

target_link_libraries(${PROJECT_NAME} PRIVATE
    Vulkan::Vulkan
    glfw
    VulkanMemoryAllocator-Hpp::VulkanMemoryAllocator-Hpp
    glm::glm
    stb
)

target_compile_definitions(${PROJECT_NAME} PRIVATE
    VULKAN_HPP_NO_STRUCT_CONSTRUCTORS
    VULKAN_HPP_DISPATCH_LOADER_DYNAMIC
    VULKAN_HPP_HANDLE_ERROR_OUT_OF_DATE_AS_SUCCESS
    GLM_FORCE_DEPTH_ZERO_TO_ONE
)

if(WIN32)
    target_compile_definitions(${PROJECT_NAME} PRIVATE
        VK_USE_PLATFORM_WIN32_KHR
        NOMINMAX
    )
endif()

set_target_properties(${PROJECT_NAME} PROPERTIES
    CXX_STANDARD 20
    CXX_STANDARD_REQUIRED ON
    CXX_EXTENSIONS OFF
)

# Post build
find_program(SLANGC_EXECUTABLE slangc REQUIRED)

function(add_slang_shader TARGET_NAME SHADER_FILE OUTPUT_NAME)
    set(SRC_PATH "${CMAKE_CURRENT_SOURCE_DIR}/shaders/${SHADER_FILE}")
    set(OUT_DIR "$<TARGET_FILE_DIR:${TARGET_NAME}>/shaders")
    set(OUT_PATH "${OUT_DIR}/${OUTPUT_NAME}")

    # Optional extra arguments (e.g., custom -entry / -stage flags)
    set(EXTRA_ARGS ${ARGN})

    if(NOT EXTRA_ARGS)
        set(EXTRA_ARGS
            -entry vsMain -stage vertex
            -entry fsMain -stage fragment
        )
    endif()

    add_custom_command(
        TARGET ${TARGET_NAME} POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E echo "Compiling ${SHADER_FILE} to ${OUTPUT_NAME}"
        COMMAND ${CMAKE_COMMAND} -E make_directory "${OUT_DIR}"
        COMMAND ${SLANGC_EXECUTABLE} "${SRC_PATH}"
        -target spirv
        -profile spirv_1_5
        ${EXTRA_ARGS}
        -o "${OUT_PATH}"
        VERBATIM
    )
endfunction()

add_slang_shader(${PROJECT_NAME} "triangle.slang" "triangle.spv")
add_slang_shader(${PROJECT_NAME} "quad.slang" "quad.spv")