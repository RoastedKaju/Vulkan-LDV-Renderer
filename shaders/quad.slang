// quad slang

struct UBOModelViewProjection
{
    float4x4 model;
    float4x4 view;
    float4x4 proj;
};
[[vk::binding(0, 0)]]
ConstantBuffer<UBOModelViewProjection> ubo;

[[vk::binding(0, 1)]]
Sampler2D tex;

struct VSInput
{
    float2 inPosition;
    float2 inUV;
};

struct VSOutput
{
    float4 position : SV_Position;
    float2 uv;
};

[shader("vertex")]
VSOutput vsMain(VSInput input)
{
    VSOutput output;
    float4 position = float4(input.inPosition, 0.0, 1.0);
    output.position = mul(ubo.proj, mul(ubo.view, mul(ubo.model, position)));
    output.uv = input.inUV;
    return output;
}

[shader("fragment")]
float4 fsMain(VSOutput vertIn) : SV_Target
{
    return tex.Sample(vertIn.uv);
}
