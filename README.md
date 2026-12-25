# LDV Renderer

LDV (Lets Do Vulkan) renderer is a modern Vulkan renderer using 1.3 version as a base,
this renderer uses Vulkan profiles for extension and feature management.

LDV renderer is designed around bindless textures, the global descriptor accessible through the context class
provides access to the bindless array of textures and samplers.

## Features

- Built using Vulkan HPP.
- Uses VMA for allocations.
- Bindless texture support.
- Buffer device address for all buffers.
- Frame sliced dynamic buffer support.
- Compute shader for processing HDR images.
- GLTF loader.
- Material system up to GLTF spec.
- Dynamic states for pipeline.
- ImGUI support.
- Free camera.
- Render pass abstraction.
- SLANG shaders.
- Reverse Z for depth buffering.

## Samples

| Sample   | Description                  | Preview                                    |
|----------|------------------------------|--------------------------------------------|
| Triangle | Simple shader based triangle | <img src="docs/triangle.jpg" width="200">  |
| Quad     | Vertex attribute fed quad    | <img src="docs/quad.jpg" width="200">      |
| Depth    | Reverse Z depth buffering    | <img src="docs/depth.jpg" width="200">     |
| MSAA     | MSAA x4 with tonemapping     | <img src="docs/offscreen.jpg" width="200"> |
| Sponza   | PBR, IBL with shadow mapping | <img src="docs/sponza.jpg" width="200">    |

## Code Example

LDV is designed to be very easy to use and mimic Open GL 4.6 in general, here is how a code snippet looks like:

```cpp
        Context ctx{};
        ctx.initialize();

        Window window{};
        window.create(&ctx, "Triangle Sample", 800, 600);

        Renderer renderer{};
        renderer.create(&ctx);

        // scene
        RenderTarget back_buffer{};
        RenderTargetDesc back_buffer_desc{.swapchain = true};
        back_buffer.create(&ctx, back_buffer_desc);

        // shader
        Shader shader{};
        shader.create(&ctx, "shaders/triangle.spv");

        // graphics pipeline
        Pipeline pipeline{};
        PipelineDesc pipeline_desc{
            .shader_module = shader.get_module(),
            .color_formats = {window.get_swapchain_format()},
        };
        pipeline.create(&ctx, pipeline_desc);

        while (!glfwWindowShouldClose(window.handle())) {
            glfwPollEvents();

            if (renderer.begin_frame(window)) {
                // pass
                renderer.begin_pass(back_buffer);
                {
                    pipeline.bind(renderer.cmd());
                    renderer.cmd().setCullMode(vk::CullModeFlagBits::eNone);
                    renderer.cmd().draw(3, 1, 0, 0);
                }
                renderer.end_pass();

                renderer.end_frame();
            }
        }
```

## Getting Started

- Clone this repository using : `git clone "https://github.com/RoastedKaju/Vulkan-LDV-Renderer.git"`

- Open the root directory with CLion, and configure CMake file, CMake file compiles the shaders on post build command.
- Build and Run the program, using the number keys to load a sample.

## Built Using

- Vulkan HPP
- Vulkan Profiles
- C++ 23
- GLFW
- VMA HPP
- GLM
- STB
- C-GLTF
- ImGUI