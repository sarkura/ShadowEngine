#pragma pack_matrix(column_major)

#include "../Common/DescriptorHeap.slang"

static const uint AtmosphereSunCapacity = 8;

cbuffer SkyConstants : register(b0)
{
    float4x4 InverseViewProjection;
    float4 CameraPosition;
    float4 Viewport;
    uint Environment;
    uint Sampler;
    uint Procedural;
    uint SunCount;
    float4 RayleighHeight;
    float4 MieTerms;
    float4 Planet;
    uint ViewSteps;
    uint LightSteps;
    uint2 Pad;
    float4 Cloud;
    uint4 CloudMaps;
    uint4 CloudVolume;
    float4 CloudAtlas;
    float4 CloudTune;
    float4 SunDirection[AtmosphereSunCapacity];
    float4 SunRadiance[AtmosphereSunCapacity];
    float4 Fog;
    float4 FogColor;
};

#include "Atmosphere.slang"

float3 ApplyHeightFog(float3 Color, float3 Direction)
{
    if (Fog.x <= 0.0 || Fog.z <= 0.0)
    {
        return Color;
    }

    const float ScaleHeight = max(Fog.y, 1.0);
    const float CameraHeight = max(Planet.z, 0.0);
    const float GroundRadius = Planet.x * 0.001;
    const float SkyRadius = Planet.y * 0.001;
    const float3 Camera = float3(0.0, (Planet.x + Planet.z) * 0.001, 0.0);
    const float ToSpace = RaySphereFar(Camera, Direction, SkyRadius);
    const float ToGround = RaySphereNear(Camera, Direction, GroundRadius);
    if (ToSpace <= 0.0)
    {
        return Color;
    }

    const float Distance = (ToGround > 0.0 ? ToGround : ToSpace) * 1000.0;
    const float Base = Fog.x * exp(-CameraHeight / ScaleHeight);
    float Optical = Base * Distance;
    if (abs(Direction.y) >= 1e-4)
    {
        Optical = Base * (1.0 - exp(-Direction.y * Distance / ScaleHeight)) * ScaleHeight / Direction.y;
    }

    const float Amount = min(1.0 - exp(-max(Optical, 0.0)), Fog.z);
    return lerp(Color, FogColor.xyz, Amount);
}

[shader("fragment")]
float4 PixelMain(float4 Position : SV_Position) : SV_Target
{
    const float2 Ndc = float2(Position.x / Viewport.x * 2.0 - 1.0, 1.0 - Position.y / Viewport.y * 2.0);
    const float4 World = mul(InverseViewProjection, float4(Ndc, 1.0, 1.0));
    const float3 Direction = normalize(World.xyz / World.w - CameraPosition.xyz);
    if (Procedural == 2)
    {
        const Texture2D TracedSky = LoadResourceDescriptor<Texture2D>(Environment);
        const SamplerState TracedSampler = LoadSamplerDescriptor<SamplerState>(Sampler);
        const float2 Uv = Position.xy / max(Viewport.xy, float2(1.0, 1.0));
        return float4(TracedSky.SampleLevel(TracedSampler, Uv, 0).rgb, 1.0);
    }

    if (Procedural != 0)
    {
        return float4(ApplyHeightFog(AtmosphereRadiance(Direction, Viewport.z), Direction), 1.0);
    }

    const TextureCube EnvironmentMap = LoadResourceDescriptor<TextureCube>(Environment);
    const SamplerState EnvironmentSampler = LoadSamplerDescriptor<SamplerState>(Sampler);
    return float4(EnvironmentMap.SampleLevel(EnvironmentSampler, Direction, 0).rgb, 1.0);
}
