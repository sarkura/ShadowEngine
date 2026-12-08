#pragma pack_matrix(column_major)

struct GpuInstance
{
    float4x4 World;
    float4x4 PreviousWorld;
    float4x4 NormalMatrix;
    float4 BoundsMin;
    float4 BoundsMax;
};
