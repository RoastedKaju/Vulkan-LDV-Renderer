struct CascadeData
{
    float4x4 viewProj[4];
    float4 splits;
    uint4 depthTextures;
    uint4 info;
};

[[vk::binding(0, 0)]] Texture2D shadowTextures[];
[[vk::binding(1, 0)]] SamplerComparisonState comparisonSamplers[];

float getCascadeShadow(CascadeData data, float3 worldPos, float viewDepth)
{
    if (viewDepth > data.splits[3])
    {
        return 1.0;
    }

    uint i = 0;
    while (i < 3 && viewDepth > data.splits[i])
    {
        i++;
    }

    float4 clip = mul(data.viewProj[i], float4(worldPos, 1.0));
    float3 ndc = clip.xyz / clip.w;
    if (ndc.z <= 0.0 || ndc.z >= 1.0)
    {
        return 1.0;
    }

    float2 uv = float2(ndc.x * 0.5 + 0.5, 0.5 - ndc.y * 0.5);

    // fade out the shadows after the max distance
    float texel = 1.0 / float(data.info.y);
    float sum = 0.0;

    for (int x = -1; x <= 1; x++)
    {
        for (int y = -1; y <= 1; y++)
        {
            sum += shadowTextures[NonUniformResourceIndex(data.depthTextures[i])].SampleCmpLevelZero(comparisonSamplers[data.info.x], uv + float2(x, y) * texel, ndc.z);
        }
    }

    float shadow = sum / 9.0;

    float fade = smoothstep(data.splits[3] * 0.85, data.splits[3], viewDepth);
    return lerp(shadow, 1.0, fade);
}