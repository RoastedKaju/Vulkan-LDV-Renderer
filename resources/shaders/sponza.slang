// sponza slang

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
    uint padding;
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

[shader("vertex")]
VSOut vsMain(VSIn input)
{
    VSOut output;
    float4 world_pos = mul(pc.object->model, float4(input.position, 1.0));
    output.position = mul(pc.frame->viewProj, world_pos);

    output.normal = mul((float3x3) pc.object->model, input.normal);

    output.color = input.color;
    output.uv = input.uv;
    return output;
}

[shader("fragment")]
float4 fsMain(VSOut input) : SV_Target
{
    float4 texel = textures[pc.material.baseColorTexture].Sample(samplers[pc.sampler], input.uv);

    if (texel.a < 0.5)
    {
        discard;
    }

    float3 n = normalize(input.normal);
    float3 light_dir = normalize(float3(0.4, 0.8, 0.6)); // towards the light, world space
    float diffuse = max(dot(n, light_dir), 0.0);
    float3 lighting = float3(0.10, 0.10, 0.20) + diffuse;

    float3 albedo = texel.rgb * input.color.rgb;
    return float4(albedo * lighting, 1.0);
}