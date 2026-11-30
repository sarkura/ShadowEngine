#pragma once

struct ForwardShadow
{
    float4 Settings;
    float4 VirtualInfo;
};

struct ForwardShadowIndices
{
    uint DirectMap;
    uint PageTable;
    uint PageSampler;
    uint DirectLightBuffer;
};
