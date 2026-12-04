#include "../Common/DescriptorHeap.slang"
#include "CubemapFace.slang"

static const uint AtmosphereSunCapacity = 8;

cbuffer AtmosphereConstants : register(b0)
{
    float2 FaceSize;
    uint Output;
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
};

#include "Atmosphere.slang"

[shader("compute")]
[numthreads(8, 8, 1)]
void ComputeMain(uint3 DispatchThreadID : SV_DispatchThreadID)
{
    if (DispatchThreadID.x >= (uint)FaceSize.x || DispatchThreadID.y >= (uint)FaceSize.y || DispatchThreadID.z >= 6)
    {
        return;
    }

    const float3 Direction = CubemapFaceDirection(DispatchThreadID.z, float2(DispatchThreadID.xy), FaceSize);
    const float PixelAngle = (AtmospherePi * 0.5) / max(FaceSize.x, 1.0);
    RWTexture2DArray<float4> Sky = LoadResourceDescriptor<RWTexture2DArray<float4>>(Output);
    Sky[DispatchThreadID] = float4(AtmosphereRadiance(Direction, PixelAngle * 0.5), 1.0);
}
