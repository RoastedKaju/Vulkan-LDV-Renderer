// quad slang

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
    output.position = float4(input.inPosition, 0.0, 1.0);
    output.color = input.inColor;
    return output;
}

[shader("fragment")]
float4 fsMain(VSOutput vertIn) : SV_Target
{
    return float4(vertIn.color, 1.0);
}
