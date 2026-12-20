// Split-sum BRDF lookup table. x = NoV, y = roughness, result = (scale, bias) for f0.
// Same visibility term as the material shader. Dispatch: (ceil(size / 8), ceil(size / 8), 1)

static const float PI = 3.14159265358979323846;
static const uint SAMPLE_COUNT = 1024;

[[vk::binding(0, 0)]] [format("rgba16f")] RWTexture2D<float4> outLut;

float radicalInverse(uint bits)
{
    bits = (bits << 16u) | (bits >> 16u);
    bits = ((bits & 0x55555555u) << 1u) | ((bits & 0xAAAAAAAAu) >> 1u);
    bits = ((bits & 0x33333333u) << 2u) | ((bits & 0xCCCCCCCCu) >> 2u);
    bits = ((bits & 0x0F0F0F0Fu) << 4u) | ((bits & 0xF0F0F0F0u) >> 4u);
    bits = ((bits & 0x00FF00FFu) << 8u) | ((bits & 0xFF00FF00u) >> 8u);
    return float(bits) * 2.3283064365386963e-10;
}

float2 hammersley(uint i, uint n)
{
    return float2(float(i) / float(n), radicalInverse(i));
}

float V_SmithGGXCorrelated(float NoV, float NoL, float a2)
{
    float gv = NoL * sqrt(NoV * NoV * (1.0 - a2) + a2);
    float gl = NoV * sqrt(NoL * NoL * (1.0 - a2) + a2);
    return 0.5 / max(gv + gl, 1e-5);
}

float2 integrateBRDF(float NoV, float roughness)
{
    float3 V = float3(sqrt(1.0 - NoV * NoV), 0.0, NoV);

    float alpha = roughness * roughness;
    float a2 = alpha * alpha;

    float A = 0.0;
    float B = 0.0;

    for (uint i = 0; i < SAMPLE_COUNT; i++)
    {
        float2 xi = hammersley(i, SAMPLE_COUNT);

        // GGX half vector in tangent space (N = +Z)
        float phi = 2.0 * PI * xi.x;
        float cosTheta = sqrt((1.0 - xi.y) / (1.0 + (a2 - 1.0) * xi.y));
        float sinTheta = sqrt(max(1.0 - cosTheta * cosTheta, 0.0));
        float3 H = float3(sinTheta * cos(phi), sinTheta * sin(phi), cosTheta);

        float3 L = normalize(2.0 * dot(V, H) * H - V);
        float NoL = saturate(L.z);
        float NoH = saturate(H.z);
        float VoH = saturate(dot(V, H));

        if (NoL > 0.0)
        {
            float vis = V_SmithGGXCorrelated(NoV, NoL, a2);
            float visWeighted = 4.0 * vis * NoL * VoH / max(NoH, 1e-5);
            float fc = pow(1.0 - VoH, 5.0);
            A += (1.0 - fc) * visWeighted;
            B += fc * visWeighted;
        }
    }

    return float2(A, B) / float(SAMPLE_COUNT);
}

[shader("compute")]
[numthreads(8, 8, 1)]
void csMain(uint3 id : SV_DispatchThreadID)
{
    uint width, height;
    outLut.GetDimensions(width, height);
    if (id.x >= width || id.y >= height)
        return;

    float NoV = max((float(id.x) + 0.5) / float(width), 1e-3);
    float roughness = (float(id.y) + 0.5) / float(height);

    float2 ab = integrateBRDF(NoV, roughness);
    outLut[id.xy] = float4(ab, 0.0, 1.0);
}
