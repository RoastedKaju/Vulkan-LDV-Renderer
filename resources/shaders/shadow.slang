struct PushConstants
{
    float4x4 lightViewProj;
    float4x4 model;
};
[[vk::push_constant]] ConstantBuffer<PushConstants> pc;

[shader("vertex")]
float4 vsMain([[vk::location(0)]] float3 position : POSITION) : SV_Position
{
    return mul(pc.lightViewProj, mul(pc.model, float4(position, 1.0)));
}