// Converts an equirectangular HDRI (row 0 = top, +Y up) into the 6 faces of a cubemap.
// Dispatch: (ceil(size / 8), ceil(size / 8), 6)

static const float PI = 3.14159265358979323846;

[[vk::binding(0, 0)]] Sampler2D panorama;
[[vk::binding(1, 0)]] [format("rgba16f")] RWTexture2DArray<float4> cubeFaces;

// Vulkan cube face order: +X, -X, +Y, -Y, +Z, -Z
// st is in [-1, 1], s goes right and t goes down across the face
float3 faceDirection(uint face, float2 st)
{
    switch (face)
    {
        case 0:
            return float3(1.0, -st.y, -st.x);
        case 1:
            return float3(-1.0, -st.y, st.x);
        case 2:
            return float3(st.x, 1.0, st.y);
        case 3:
            return float3(st.x, -1.0, -st.y);
        case 4:
            return float3(st.x, -st.y, 1.0);
        default:
            return float3(-st.x, -st.y, -1.0);
    }
}

[shader("compute")]
[numthreads(8, 8, 1)]
void csMain(uint3 id : SV_DispatchThreadID)
{
    uint width, height, layers;
    cubeFaces.GetDimensions(width, height, layers);
    if (id.x >= width || id.y >= height)
        return;

    float2 st =(float2(id.xy) + 0.5) / float2(width, height) * 2.0 - 1.0;
    float3 dir = normalize(faceDirection(id.z, st));

    float2 uv = float2(atan2(dir.z, dir.x) /(2.0 * PI) + 0.5, acos(clamp(dir.y, -1.0, 1.0)) / PI);

    cubeFaces[id] = panorama.SampleLevel(uv, 0.0);
}
