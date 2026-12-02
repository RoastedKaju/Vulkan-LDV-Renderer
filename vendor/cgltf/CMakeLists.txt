add_library(cgltf INTERFACE)

target_include_directories(cgltf
    INTERFACE
    ${CMAKE_CURRENT_SOURCE_DIR}/include
)

# silence compiler warnings from third-party header when consumed
if(MSVC)
    target_compile_options(cgltf INTERFACE /W3)
else()
    target_compile_options(cgltf INTERFACE -Wno-unused-function)
endif()