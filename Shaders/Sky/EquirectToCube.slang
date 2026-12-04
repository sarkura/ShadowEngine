#pragma pack_matrix(column_major)

#include "../Common/DescriptorHeap.slang"
#include "../Light/ImageBasedLighting.slang"
#include "CubemapFace.slang"

cbuffer CubeConstants : register(b0)
{
    float2 DestSize;
    uint Face;
    uint Pad0;
    uint Source;
    uint Sampler;
    uint2 Pad1;
};

[shader("fragment")]
float4 PixelMain(float4 Position : SV_Position) : SV_Target
{
    const float3 Direction = CubemapFaceDirection(Face, Position.xy, DestSize);
    const Texture2D EnvironmentMap = LoadResourceDescriptor<Texture2D>(Source);
    const SamplerState EnvironmentSampler = LoadSamplerDescriptor<SamplerState>(Sampler);
    return float4(SampleEquirect(EnvironmentMap, EnvironmentSampler, Direction), 1.0);
}
