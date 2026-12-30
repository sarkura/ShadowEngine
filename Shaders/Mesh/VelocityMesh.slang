#include "MeshletCommon.slang"
#include "InstanceCommon.slang"
#include "../Common/PerObject.slang"

StructuredBuffer<GpuInstance> Instances : register(t4);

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

[shader("mesh")]
[outputtopology("triangle")]
[numthreads(128, 1, 1)]
void MeshMain(
    uint3 GroupId : SV_GroupID,
    uint GroupThread : SV_GroupThreadID,
    out vertices VelocityOutput Vertices[64],
    out indices uint3 Triangles[124])
{
    const GpuInstance DrawInstance = Instances[GroupId.y];
    const GpuMeshlet Meshlet = MeshletRecords[GroupId.x];
    const bool bVisible = MeshletVisible(PerObject.ViewProjection, DrawInstance.World, Meshlet);
    uint VertexCount = 0;
    uint TriangleCount = 0;
    if (bVisible)
    {
        VertexCount = Meshlet.VertexCount;
        TriangleCount = Meshlet.PrimitiveCount;
    }
    SetMeshOutputCounts(VertexCount, TriangleCount);

    if (GroupThread < VertexCount)
    {
        const MeshVertexData Input = LoadMeshVertex(MeshletVertexIds[Meshlet.VertexOffset + GroupThread]);
        VelocityOutput Output;
        const float4 Position = float4(Input.Position, 1.0);
        const float4 WorldPosition = mul(DrawInstance.World, Position);
        const float4 CurrentClip = mul(PerObject.ViewProjection, WorldPosition);
        const float4 UnjitteredClip = mul(PerObject.UnjitteredViewProjection, WorldPosition);
        const float4 PreviousClip = mul(PerObject.PreviousViewProjection, mul(DrawInstance.PreviousWorld, Position));
        Output.Position = CurrentClip;
        Output.CurrentUv = ClipToUv(UnjitteredClip);
        Output.PreviousUv = ClipToUv(PreviousClip);
        Vertices[GroupThread] = Output;
    }

    if (GroupThread < TriangleCount)
    {
        const uint Base = Meshlet.PrimitiveOffset + GroupThread * 3;
        Triangles[GroupThread] = uint3(
            MeshletPrimitives[Base],
            MeshletPrimitives[Base + 1],
            MeshletPrimitives[Base + 2]);
    }
}
