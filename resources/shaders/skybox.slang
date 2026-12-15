// Fullscreen-triangle skybox

struct SkyboxPush
{
    // view matrix without translation
    column_major float4x4 invViewProj;
    uint textureIndex;
    uint samplerIndex;
};

[[vk::push_constant]] ConstantBuffer<SkyboxPush> push;

[[vk::binding(0, 0)]] TextureCube cubemaps[];
[[vk::binding(1, 0)]] SamplerState samplers[];

struct VSOutput
{
    float4 position : SV_Position;
    float3 direction : TEXCOORD0;
};

[shader("vertex")]
VSOutput vsMain(uint vertexId : SV_VertexID)
{
    float2 ndc = float2((vertexId << 1) & 2, vertexId & 2) * 2.0 - 1.0;

    VSOutput output;
    output.position = float4(ndc, 0.99999, 1.0);

    float4 world = mul(push.invViewProj, float4(ndc, 1.0, 1.0));
    output.direction = world.xyz / world.w;
    return output;
}

[shader("fragment")]
float4 fsMain(VSOutput input) : SV_Target
{
    return cubemaps[push.textureIndex].Sample(samplers[push.samplerIndex], normalize(input.direction));
}