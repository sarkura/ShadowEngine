#include "InstanceCommon.slang"
#include "../Common/DescriptorHeap.slang"

cbuffer CullConstants : register(b0)
{
    float4 Planes[6];
    uint SceneBuffer;
    uint RangeBuffer;
    uint VisibleBuffer;
    uint CounterBuffer;
    uint ArgumentBuffer;
    uint InstanceCount;
    uint GroupCount;
    uint CullPad;
};

struct GpuInstanceRange
{
    uint First;
    uint Count;
    uint MeshletCount;
    uint RangePad;
};

bool AabbOutside(float4 Plane, float3 BoundsMin, float3 BoundsMax)
{
    const float3 Positive = float3(
        Plane.x >= 0.0 ? BoundsMax.x : BoundsMin.x,
        Plane.y >= 0.0 ? BoundsMax.y : BoundsMin.y,
        Plane.z >= 0.0 ? BoundsMax.z : BoundsMin.z);
    return dot(Plane.xyz, Positive) + Plane.w < 0.0;
}

[shader("compute")]
[numthreads(64, 1, 1)]
void ClearMain(uint3 DispatchId : SV_DispatchThreadID)
{
    if (DispatchId.x >= GroupCount)
    {
        return;
    }

    RWStructuredBuffer<uint> Counters = LoadResourceDescriptor<RWStructuredBuffer<uint>>(CounterBuffer);
    Counters[DispatchId.x] = 0;
}

[shader("compute")]
[numthreads(64, 1, 1)]
void CullMain(uint3 DispatchId : SV_DispatchThreadID)
{
    if (DispatchId.x >= InstanceCount)
    {
        return;
    }

    const StructuredBuffer<GpuInstance> Scene = LoadResourceDescriptor<StructuredBuffer<GpuInstance>>(SceneBuffer);
    const StructuredBuffer<GpuInstanceRange> Ranges = LoadResourceDescriptor<StructuredBuffer<GpuInstanceRange>>(RangeBuffer);
    const GpuInstance Item = Scene[DispatchId.x];
    const uint Group = asuint(Item.BoundsMax.w);
    if (Group >= GroupCount)
    {
        return;
    }

    [unroll]
    for (uint Plane = 0; Plane < 6; ++Plane)
    {
        if (AabbOutside(Planes[Plane], Item.BoundsMin.xyz, Item.BoundsMax.xyz))
        {
            return;
        }
    }

    RWStructuredBuffer<uint> Counters = LoadResourceDescriptor<RWStructuredBuffer<uint>>(CounterBuffer);
    uint Slot;
    InterlockedAdd(Counters[Group], 1, Slot);
    const GpuInstanceRange Range = Ranges[Group];
    if (Slot >= Range.Count)
    {
        return;
    }

    RWStructuredBuffer<GpuInstance> Visible = LoadResourceDescriptor<RWStructuredBuffer<GpuInstance>>(VisibleBuffer);
    Visible[Range.First + Slot] = Item;
}

[shader("compute")]
[numthreads(64, 1, 1)]
void ArgsMain(uint3 DispatchId : SV_DispatchThreadID)
{
    if (DispatchId.x >= GroupCount)
    {
        return;
    }

    const StructuredBuffer<GpuInstanceRange> Ranges = LoadResourceDescriptor<StructuredBuffer<GpuInstanceRange>>(RangeBuffer);
    const RWStructuredBuffer<uint> Counters = LoadResourceDescriptor<RWStructuredBuffer<uint>>(CounterBuffer);
    RWByteAddressBuffer Arguments = LoadResourceDescriptor<RWByteAddressBuffer>(ArgumentBuffer);
    const GpuInstanceRange Range = Ranges[DispatchId.x];
    const uint Count = min(Counters[DispatchId.x], Range.Count);
    const uint Offset = DispatchId.x * 12;
    Arguments.Store(Offset, Range.MeshletCount);
    Arguments.Store(Offset + 4, Count);
    Arguments.Store(Offset + 8, 1);
}
