struct VSOut {
    float4 position : SV_Position;
    float2 uv : TEXCOORD0;
};

struct PushConstants {
    uint texture;
    uint sampler;
    float exposure;
};
[[vk::push_constant]] ConstantBuffer<PushConstants> pc;

[[vk::binding(0, 0)]] Texture2D textures[];
[[vk::binding(1, 0)]] SamplerState samplers[];

[shader("vertex")]
VSOut vsMain(uint vertex_id : SV_VertexID) {
    // one triangle that covers the screen: uv (0,0) (2,0) (0,2)
    float2 uv = float2((vertex_id << 1) & 2, vertex_id & 2);

    VSOut output;
    output.position = float4(uv * 2.0 - 1.0, 0.0, 1.0);
    output.uv = float2(uv.x, 1.0 - uv.y); // clip space is Y-up, image rows go top to bottom
    return output;
}

// ACES filmic curve
float3 tonemap_aces(float3 x) {
    return saturate((x * (2.51 * x + 0.03)) / (x * (2.43 * x + 0.59) + 0.14));
}

[shader("fragment")]
float4 fsMain(VSOut input) : SV_Target {
    float3 hdr = textures[pc.texture].Sample(samplers[pc.sampler], input.uv).rgb * pc.exposure;
    return float4(tonemap_aces(hdr), 1.0); // the sRGB swapchain encodes on write
}