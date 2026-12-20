// Prefiltered specular environment map. One dispatch per mip, push.roughness = mip / (mips - 1).
// GGX importance sampling with V = N = R, reading from the mip chain of the environment.
// Dispatch: (ceil(mipSize / 8), ceil(mipSize / 8), 6)

static const float PI = 3.14159265358979323846;

struct Push
{
    float roughness;
    uint sampleCount;
    uint envSize; // face size of the environment cube (mip 0)
    uint padding;
};
[[vk::push_constant]] ConstantBuffer<Push> push;

[[vk::binding(0, 0)]] SamplerCube envMap;
[[vk::binding(1, 0)]] [format("rgba16f")] RWTexture2DArray<float4> outFaces;

float3 faceDirection(uint face, float2 st)
{
    switch (face)
    {
    case 0:  return float3( 1.0, -st.y, -st.x);
    case 1:  return float3(-1.0, -st.y,  st.x);
    case 2:  return float3( st.x,  1.0,  st.y);
    case 3:  return float3( st.x, -1.0, -st.y);
    case 4:  return float3( st.x, -st.y,  1.0);
    default: return float3(-st.x, -st.y, -1.0);
    }
}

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

float D_GGX(float NoH, float a2)
{
    float d = NoH * NoH * (a2 - 1.0) + 1.0;
    return a2 / (PI * d * d);
}

// returns a world space half vector, a2 = (roughness * roughness)^2
float3 importanceSampleGGX(float2 xi, float3 N, float a2)
{
    float phi = 2.0 * PI * xi.x;
    float cosTheta = sqrt((1.0 - xi.y) / (1.0 + (a2 - 1.0) * xi.y));
    float sinTheta = sqrt(max(1.0 - cosTheta * cosTheta, 0.0));

    float3 up = abs(N.y) < 0.999 ? float3(0.0, 1.0, 0.0) : float3(1.0, 0.0, 0.0);
    float3 T = normalize(cross(up, N));
    float3 B = cross(N, T);
    return normalize(T * (sinTheta * cos(phi)) + B * (sinTheta * sin(phi)) + N * cosTheta);
}

[shader("compute")]
[numthreads(8, 8, 1)]
void csMain(uint3 id : SV_DispatchThreadID)
{
    uint width, height, layers;
    outFaces.GetDimensions(width, height, layers);
    if (id.x >= width || id.y >= height)
        return;

    float2 st = (float2(id.xy) + 0.5) / float2(width, height) * 2.0 - 1.0;
    float3 N = normalize(faceDirection(id.z, st));

    // mirror: just copy the environment
    if (push.roughness < 0.001)
    {
        outFaces[id] = float4(envMap.SampleLevel(N, 0.0).rgb, 1.0);
        return;
    }

    float alpha = push.roughness * push.roughness;
    float a2 = alpha * alpha;
    float texelSolidAngle = 4.0 * PI / (6.0 * float(push.envSize) * float(push.envSize));

    float3 sum = float3(0.0, 0.0, 0.0);
    float weight = 0.0;
    for (uint i = 0; i < push.sampleCount; i++)
    {
        float2 xi = hammersley(i, push.sampleCount);
        float3 H = importanceSampleGGX(xi, N, a2);
        float3 L = normalize(2.0 * dot(N, H) * H - N); // V = N

        float NoL = dot(N, L);
        if (NoL > 0.0)
        {
            float NoH = saturate(dot(N, H));
            // pdf = D * NoH / (4 * VoH) and VoH == NoH when V == N
            float pdf = D_GGX(NoH, a2) * 0.25 + 1e-4;
            float sampleSolidAngle = 1.0 / (float(push.sampleCount) * pdf);
            float lod = max(0.5 * log2(sampleSolidAngle / texelSolidAngle) + 1.0, 0.0);

            sum += envMap.SampleLevel(L, lod).rgb * NoL;
            weight += NoL;
        }
    }

    outFaces[id] = float4(sum / max(weight, 1e-4), 1.0);
}
