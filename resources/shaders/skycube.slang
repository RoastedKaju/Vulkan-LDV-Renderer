// Cube skybox

struct SkyboxPush
{
    // projection * view, with the view translation removed
    column_major float4x4 viewProj;
    uint textureIndex;
    uint samplerIndex;
};
[[vk::push_constant]] ConstantBuffer<SkyboxPush> push;

[[vk::binding(0, 0)]] TextureCube cubemaps[];
[[vk::binding(1, 0)]] SamplerState samplers[];

static const float3 corners[8] =
{
    float3(-1, -1, -1), float3(1, -1, -1), float3(-1, 1, -1), float3(1, 1, -1),
    float3(-1, -1, 1), float3(1, -1, 1), float3(-1, 1, 1), float3(1, 1, 1),
};

static const uint indices[36] =
{
    0, 2, 1, 1, 2, 3, // -Z
    4, 5, 6, 5, 7, 6, // +Z
    0, 4, 2, 2, 4, 6, // -X
    1, 3, 5, 3, 7, 5, // +X
    0, 1, 4, 1, 5, 4, // -Y
    2, 6, 3, 3, 6, 7, // +Y
};

struct VSOutput
{
    float4 position : SV_Position;
    float3 direction : TEXCOORD0;
};

[shader("vertex")]
VSOutput vsMain(uint vertexId : SV_VertexID)
{
    float3 pos = corners[indices[vertexId]];
    float4 clip = mul(push.viewProj, float4(pos, 1.0));

    VSOutput output;
    // z = 0.00001 * w gives a depth of 0.00001 after the perspective divide.
    // Reverse-Z: 0 is the far plane, so the sky sits just in front of the cleared 0.0.
    output.position = float4(clip.xy, clip.w * 0.00001, clip.w);
    output.direction = pos;
    return output;
}

[shader("fragment")]
float4 fsMain(VSOutput input) : SV_Target
{
    return cubemaps[push.textureIndex].Sample(samplers[push.samplerIndex], input.direction);
}