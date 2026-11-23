add_library(stb INTERFACE)

target_include_directories(stb
    INTERFACE
    ${CMAKE_CURRENT_SOURCE_DIR}/include
)

# silence compiler warnings from third-party header when consumed
if(MSVC)
    target_compile_options(stb INTERFACE /W3)
else()
    target_compile_options(stb INTERFACE -Wno-unused-function)
endif()