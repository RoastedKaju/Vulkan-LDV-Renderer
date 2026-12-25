static const float PI = 3.14159265358979323846;

struct VSIn
{
    [[vk::location(0)]] float3 position : POSITION;
    [[vk::location(1)]] float3 normal : NORMAL;
    [[vk::location(2)]] float4 color : COLOR;
    [[vk::location(3)]] float2 uv : TEXCOORD0;
    [[vk::location(4)]] float4 tangent : TANGENT;
};

struct VSOut
{
    float4 position : SV_Position;
    float3 worldPos : TEXCOORD0;
    float3 normal : TEXCOORD1;
    float4 tangent : TEXCOORD2;
    float4 color : COLOR;
    float2 uv : TEXCOORD3;
};

struct FrameData
{
    float4x4 view;
    float4x4 proj;
    float4x4 viewProj;
    float4 cameraPos; // xyz = world space camera position
    float4 iblParams;
    float4 sunDirection;
    float4 sunColor;
    float4x4 lightViewProj;
    uint4 shadowInfo;
};

struct ObjectData
{
    float4x4 model;
};

struct Material
{
    float4 baseColorFactor;
    float4 emissiveFactor;
    float metallicFactor;
    float roughnessFactor;
    float normalScale;
    float occlusionStrength;
    float alphaCutoff;
    uint alphaMode; // 0 opaque, 1 mask, 2 blend
    uint baseColorTexture;
    uint metallicRoughnessTexture;
    uint normalTexture;
    uint occlusionTexture;
    uint emissiveTexture;
    uint doubleSided;
};

struct PushConstants
{
    FrameData *frame;
    ObjectData *object;
    Material material;
    uint sampler;
};
[[vk::push_constant]] ConstantBuffer<PushConstants> pc;

[[vk::binding(0, 0)]] Texture2D textures[];
[[vk::binding(1, 0)]] SamplerState samplers[];
[[vk::binding(1, 0)]] SamplerComparisonState comparisonSamplers[];

[[vk::binding(0, 1)]] SamplerCube irradianceMap;
[[vk::binding(1, 1)]] SamplerCube prefilteredMap;
[[vk::binding(2, 1)]] Sampler2D brdfLut;


[shader("vertex")]
VSOut vsMain(VSIn input)
{
    VSOut output;
    float4 world_pos = mul(pc.object->model, float4(input.position, 1.0));
    output.position = mul(pc.frame->viewProj, world_pos);
    output.worldPos = world_pos.xyz;

    // fine for uniform scale, non-uniform scale would need the inverse transpose
    float3x3 model3 =(float3x3) pc.object->model;
    output.normal = mul(model3, input.normal);
    output.tangent = float4(mul(model3, input.tangent.xyz), input.tangent.w);

    output.color = input.color;
    output.uv = input.uv;
    return output;
}

// ---------------------------------------------------------------------------
// BRDF pieces from the glTF spec (appendix B)
// ---------------------------------------------------------------------------

float D_GGX(float NoH, float a2)
{
    float d = NoH * NoH *(a2 - 1.0) + 1.0;
    return a2 /(PI * d * d);
}

float V_SmithGGXCorrelated(float NoV, float NoL, float a2)
{
    float gv = NoL * sqrt(NoV * NoV *(1.0 - a2) + a2);
    float gl = NoV * sqrt(NoL * NoL *(1.0 - a2) + a2);
    return 0.5 / max(gv + gl, 1e-5);
}

float3 F_Schlick(float3 f0, float VoH)
{
    return f0 +(1.0 - f0) * pow(1.0 - VoH, 5.0);
}

// ---------------------------------------------------------------------------
// Normal mapping. Uses the tangent from the file, or builds a frame from
// screen space derivatives when the mesh has none (tangent.w == 0).
// ---------------------------------------------------------------------------

float3 getWorldNormal(VSOut input, float3 normalTexel, bool frontFacing)
{
    float3 ng = normalize(input.normal);
    float3 t;
    float3 b;

    if (dot(input.tangent.xyz, input.tangent.xyz) > 1e-8)
    {
        t = normalize(input.tangent.xyz - ng * dot(ng, input.tangent.xyz));
        b = cross(ng, t) * input.tangent.w;
    }
    else
    {
        float2 uv_dx = ddx(input.uv);
        float2 uv_dy = ddy(input.uv);
        float det = uv_dx.x * uv_dy.y - uv_dy.x * uv_dx.y;
        if (abs(det) < 1e-12)
        {
            return frontFacing ? ng : -ng; // degenerate-uv
        }

        float3 t_ =(uv_dy.y * ddx(input.worldPos) - uv_dx.y * ddy(input.worldPos)) / det;
        t = normalize(t_ - ng * dot(ng, t_));
        b = cross(ng, t);
    }

    if (!frontFacing)
    {
        t = -t;
        b = -b;
        ng = -ng;
    }

    float3 nTS = normalTexel * 2.0 - 1.0;
    nTS.xy *= pc.material.normalScale;
    return normalize(t * nTS.x + b * nTS.y + ng * nTS.z);
}

float getShadow(float3 worldPos)
{
    float4 clip = mul(pc.frame->lightViewProj, float4(worldPos, 1.0));
    float3 ndc = clip.xyz / clip.w;
    if (ndc.z <= 0.0 || ndc.z >= 1.0)
    {
        return 1.0;
    }

    // y is flipped because of your negative viewport
    float2 uv = float2(ndc.x * 0.5 + 0.5, 0.5 - ndc.y * 0.5);
    return textures[pc.frame->shadowInfo.x].SampleCmpLevelZero(comparisonSamplers[pc.frame->shadowInfo.y], uv, ndc.z);
}


[shader("fragment")]
float4 fsMain(VSOut input, bool isFront : SV_IsFrontFace) : SV_Target
{
    Material m = pc.material;
    SamplerState smp = samplers[pc.sampler];

    float4 baseColor = textures[m.baseColorTexture].Sample(smp,
        input.uv) * m.baseColorFactor * input.color;
    float3 mr = textures[m.metallicRoughnessTexture].Sample(smp, input.uv).rgb;
    float3 normalTexel = textures[m.normalTexture].Sample(smp, input.uv).rgb;
    float ao = textures[m.occlusionTexture].Sample(smp, input.uv).r;
    float3 emissive = textures[m.emissiveTexture].Sample(smp, input.uv).rgb * m.emissiveFactor.rgb;

    // Do this before discard so you don't have speckles along the edges of cut outs
    float3 N = getWorldNormal(input, normalTexel, isFront);

    // alpha mask. Blend (2) is drawn as opaque until we have a blended pass.
    if (m.alphaMode == 1 && baseColor.a < m.alphaCutoff)
    {
        discard;
    }

    float roughness = clamp(mr.g * m.roughnessFactor, 0.045, 1.0);
    float metallic = saturate(mr.b * m.metallicFactor);
    float occlusion = lerp(1.0, ao, m.occlusionStrength);

    float3 diffuseColor = baseColor.rgb *(1.0 - metallic);
    float3 f0 = lerp(float3(0.04, 0.04, 0.04), baseColor.rgb, metallic);
    float a = roughness * roughness;
    float a2 = a * a;

    // --- vectors ---
    float3 V = normalize(pc.frame->cameraPos.xyz - input.worldPos);
    float3 L = pc.frame->sunDirection.xyz;
    float3 H = normalize(V + L);

    float NoL = saturate(dot(N, L));
    float NoV = max(dot(N, V), 1e-4);
    float NoH = saturate(dot(N, H));
    float VoH = saturate(dot(V, H));

    // --- direct light ---
    float3 lightRadiance = pc.frame->sunColor.rgb * pc.frame->sunColor.w;

    float3 F = F_Schlick(f0, VoH);
    float3 specular = F * D_GGX(NoH, a2) * V_SmithGGXCorrelated(NoV, NoL, a2);
    float3 diffuse =(1.0 - F) * diffuseColor / PI;
    float3 direct =(diffuse + specular) * lightRadiance * NoL;

    // --- IBL ---
    float3 R = reflect(-V, N);
    float2 ab = brdfLut.Sample(float2(NoV, roughness)).rg;
    float3 specAlbedo = f0 * ab.x + ab.y;

    float3 irradiance = irradianceMap.Sample(N).rgb;
    float3 prefiltered = prefilteredMap.SampleLevel(R, roughness * pc.frame->iblParams.x).rgb;

    float3 indirect =
    (irradiance * diffuseColor *(1.0 - specAlbedo) + prefiltered * specAlbedo) * occlusion * pc.frame->iblParams.y;

    float shadow = getShadow(input.worldPos);

    float3 color = direct * shadow + indirect + emissive;
    return float4(color, 1.0);
}
