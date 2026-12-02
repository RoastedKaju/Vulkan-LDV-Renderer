// mesh slang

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

[[vk::binding(0, 2)]]
Sampler2D textures[4096];

struct VSInput
{
    float3 inPosition;
    float3 inNormal;
    float2 inUV;
};

struct VSOutput
{
    float4 position : SV_Position;
    float3 normal;
    float2 uv;
};

[shader("vertex")]
VSOutput vsMain(VSInput input)
{
    VSOutput output;
    float4 position = float4(input.inPosition, 1.0);
    output.position = mul(ubo.proj, mul(ubo.view, mul(ubo.model, position)));
    output.normal = mul(ubo.model, float4(input.inNormal, 0.0)).xyz;
    output.uv = input.inUV;
    return output;
}

[shader("fragment")]
float4 fsMain(VSOutput vertIn) : SV_Target
{
    // hard coded index
    uint textureIndex = 0;
    float4 color = textures[textureIndex].Sample(vertIn.uv);

    // temporary directional light so the shape is readable
    float3 lightDir = normalize(float3(0.5, 1.0, 0.8));
    float diffuse = max(dot(normalize(vertIn.normal), lightDir), 0.0);
    return float4(color.rgb * (0.2 + 0.8 * diffuse), color.a);
}
