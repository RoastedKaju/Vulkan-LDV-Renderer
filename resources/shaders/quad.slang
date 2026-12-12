// quad slang

struct VSInput {
    [[vk::location(0)]] float3 position;
    [[vk::location(1)]] float3 color;
};

struct VSOutput {
    float4 position : SV_Position;
    [[vk::location(0)]] float3 color;
};

struct FSOutput {
    [[vk::location(0)]] float4 color : SV_Target0;
};

[shader("vertex")]
VSOutput vsMain(VSInput input) {
    VSOutput output;
    output.position = float4(input.position, 1.0);
    output.color = input.color;
    return output;
}

[shader("fragment")]
FSOutput fsMain(VSOutput input) {
    FSOutput output;
    output.color = float4(input.color, 1.0);
    return output;
}