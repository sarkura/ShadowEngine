#pragma pack_matrix(column_major)

#include "../Common/PerObject.slang"

struct VelocityInput
{
    float3 Position : POSITION;
};

struct VelocityOutput
{
    float4 Position : SV_Position;
    noperspective float2 CurrentUv : CURRENT_UV;
    noperspective float2 PreviousUv : PREVIOUS_UV;
};

float2 ClipToUv(float4 Clip)
{
    return Clip.xy / Clip.w * float2(0.5, -0.5) + 0.5;
}

cbuffer VelocityConstants : register(b0)
{
    PerObjectData PerObject;
};

[shader("vertex")]
VelocityOutput VertexMain(VelocityInput Input)
{
    VelocityOutput Output;
    const float4 Position = float4(Input.Position, 1.0);
    const float4 CurrentClip = mul(PerObject.ViewProjection, mul(PerObject.World, Position));
    const float4 UnjitteredClip = mul(PerObject.UnjitteredViewProjection, mul(PerObject.World, Position));
    const float4 PreviousClip = mul(PerObject.PreviousViewProjection, mul(PerObject.PreviousWorld, Position));
    Output.Position = CurrentClip;
    Output.CurrentUv = ClipToUv(UnjitteredClip);
    Output.PreviousUv = ClipToUv(PreviousClip);
    return Output;
}

[shader("fragment")]
float4 PixelMain(VelocityOutput Input) : SV_Target
{
    return float4(Input.PreviousUv - Input.CurrentUv, 0.0, 0.0);
}
