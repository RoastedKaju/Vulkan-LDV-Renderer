// quad slang

struct UBOModelViewProjection
{
    float4x4 model;
    float4x4 view;
    float4x4 proj;
};

struct UBOColor
{
    float3 color;
};

[[vk::binding(0, 0)]]
ConstantBuffer<UBOModelViewProjection> ubo;

[[vk::binding(0, 1)]]
ConstantBuffer<UBOColor> ubo_color;

struct VSInput
{
    float2 inPosition;
    float3 inColor;
};

struct VSOutput
{
    float4 position : SV_Position;
    float3 color;
};

[shader("vertex")]
VSOutput vsMain(VSInput input)
{
    VSOutput output;
    float4 position = float4(input.inPosition, 0.0, 1.0);
    output.position = mul(ubo.proj, mul(ubo.view, mul(ubo.model, position)));
    output.color = ubo_color.color;
    return output;
}

[shader("fragment")]
float4 fsMain(VSOutput vertIn) : SV_Target
{
    return float4(vertIn.color, 1.0);
}
