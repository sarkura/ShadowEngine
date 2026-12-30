#include "../Common/DescriptorHeap.slang"

#ifndef SHADOW_CONSTANTS_DEFINED
#define SHADOW_CONSTANTS_DEFINED
#include "../Common/ForwardLights.slang"
#include "../Common/ForwardShadow.slang"
cbuffer ShadowSampleConstants
{
    ForwardShadow Shadow;
    ForwardShadowIndices ShadowIndices;
};
#endif

bool ReadVirtualPage(
    float2 Uv,
    float Level,
    float Reference,
    Texture2D Atlas,
    Texture2D Pages,
    SamplerState PointSampler,
    out float Visibility)
{
    Visibility = 1.0;
    const float PagesPerAxis = Shadow.VirtualInfo.x;
    const float PageSize = Shadow.VirtualInfo.y;
    const float2 VirtualTexel = Uv * PagesPerAxis * PageSize;
    const int PageSizeInt = int(PageSize);
    const int2 Page = int2(floor(VirtualTexel / PageSize));
    if (Page.x < 0 || Page.y < 0 || Page.x >= int(PagesPerAxis) || Page.y >= int(PagesPerAxis))
    {
        return false;
    }

    const float2 PageUv = frac(VirtualTexel / PageSize);
    const float TableHeight = PagesPerAxis * Shadow.Settings.x;
    const float2 TableUv = float2(
        (float(Page.x) + 0.5) / PagesPerAxis,
        (Level * PagesPerAxis + float(Page.y) + 0.5) / TableHeight);
    const float4 Entry = Pages.SampleLevel(PointSampler, TableUv, 0);
    if (Entry.b < 0.5)
    {
        return false;
    }

    const int2 Physical = int2(floor(Entry.r * 255.0 + 0.5), floor(Entry.g * 255.0 + 0.5));
    const int2 Local = clamp(int2(floor(PageUv * PageSize)), int2(0, 0), int2(PageSizeInt - 1, PageSizeInt - 1));
    const float Depth = Atlas.Load(int3(Physical * PageSizeInt + Local, 0)).r;
    Visibility = Reference <= Depth ? 1.0 : 0.0;
    return true;
}

float ClipShadowBias(float4 Row0, float4 Row2, float4 Row3, float3 Normal, float3 ToLight, float BaseBias)
{
    if (dot(Row3.xyz, Row3.xyz) > 1e-6)
    {
        return BaseBias;
    }

    const float Resolution = max(Shadow.VirtualInfo.x * Shadow.VirtualInfo.y, 1.0);
    const float TexelWorld = (2.0 / Resolution) / max(length(Row0.xyz), 1e-5);
    const float DepthPerMeter = length(Row2.xyz);
    const float NdotL = saturate(dot(normalize(Normal), normalize(ToLight)));
    const float Slope = sqrt(saturate(1.0 - NdotL * NdotL)) / max(NdotL, 0.08);
    return max(BaseBias, DepthPerMeter * TexelWorld * (1.5 + Slope) + 0.0002);
}

bool EvaluateClipLevel(
    float4 Row0,
    float4 Row1,
    float4 Row2,
    float4 Row3,
    float Level,
    float3 SamplePosition,
    float Bias,
    float3 Normal,
    float3 ToLight,
    Texture2D Atlas,
    Texture2D Pages,
    SamplerState PointSampler,
    out float Visibility)
{
    Visibility = 1.0;
    const float4 Homogeneous = float4(SamplePosition, 1.0);
    const float4 Clip = float4(dot(Row0, Homogeneous), dot(Row1, Homogeneous), dot(Row2, Homogeneous), dot(Row3, Homogeneous));
    if (Clip.w <= 0.0)
    {
        return false;
    }

    const float3 Ndc = Clip.xyz / Clip.w;
    const float2 Uv = float2(Ndc.x * 0.5 + 0.5, -Ndc.y * 0.5 + 0.5);
    if (Uv.x < 0.0 || Uv.y < 0.0 || Uv.x > 1.0 || Uv.y > 1.0 || Ndc.z < 0.0 || Ndc.z > 1.0)
    {
        return false;
    }

    const float PagesPerAxis = Shadow.VirtualInfo.x;
    const int2 Page = int2(floor(Uv * PagesPerAxis));
    const float TableHeight = PagesPerAxis * Shadow.Settings.x;
    const float2 TableUv = float2(
        (float(Page.x) + 0.5) / PagesPerAxis,
        (Level * PagesPerAxis + float(Page.y) + 0.5) / TableHeight);
    if (Pages.SampleLevel(PointSampler, TableUv, 0).b < 0.5)
    {
        return false;
    }

    const float Reference = Ndc.z - ClipShadowBias(Row0, Row2, Row3, Normal, ToLight, Bias);
    const float Texel = 1.0 / (PagesPerAxis * Shadow.VirtualInfo.y);
    float Sum = 0.0;
    float Weight = 0.0;
    [unroll]
    for (int Y = -1; Y <= 1; ++Y)
    {
        [unroll]
        for (int X = -1; X <= 1; ++X)
        {
            float Tap = 1.0;
            if (ReadVirtualPage(Uv + float2(X, Y) * Texel * 0.5, Level, Reference, Atlas, Pages, PointSampler, Tap))
            {
                Sum += Tap;
                Weight += 1.0;
            }
        }
    }
    if (Weight <= 0.0)
    {
        return false;
    }

    Visibility = Sum / Weight;
    return true;
}

float DirectShadowFade(ForwardDirectLight Light, float3 WorldPosition, float3 Camera)
{
    const float FadeStart = Light.Shadow.z;
    const float FadeEnd = Light.Shadow.w;
    if (FadeEnd <= FadeStart)
    {
        return 1.0;
    }

    const float3 Direction = normalize(Light.Direction.xyz);
    const float3 UpAxis = abs(Direction.y) > 0.99 ? float3(0.0, 0.0, 1.0) : float3(0.0, 1.0, 0.0);
    const float3 Right = normalize(cross(Direction, UpAxis));
    const float3 Up = cross(Right, Direction);
    const float3 Offset = WorldPosition - Camera;
    const float Reach = max(abs(dot(Offset, Right)), abs(dot(Offset, Up)));
    return saturate((FadeEnd - Reach) / (FadeEnd - FadeStart));
}

float DirectShadowVisibility(ForwardDirectLight Light, float3 WorldPosition, float3 Normal, float3 Camera)
{
    if (Light.Shadow.x <= 0.0)
    {
        return 1.0;
    }

    if (ShadowIndices.DirectMap == 0xffffffff || ShadowIndices.PageTable == 0xffffffff ||
        ShadowIndices.PageSampler == 0xffffffff)
    {
        return 1.0;
    }

    const float3 UnitNormal = normalize(Normal);
    const float3 ToLight = normalize(-Light.Direction.xyz);
    const float3 SamplePosition = WorldPosition + (UnitNormal + ToLight) * Shadow.Settings.y;
    const Texture2D Atlas = LoadResourceDescriptor<Texture2D>(ShadowIndices.DirectMap);
    const Texture2D Pages = LoadResourceDescriptor<Texture2D>(ShadowIndices.PageTable);
    const SamplerState PointSampler = LoadSamplerDescriptor<SamplerState>(ShadowIndices.PageSampler);
    const float Slope = 1.0 - saturate(dot(UnitNormal, ToLight));
    const float Bias = 0.0004 + Slope * 0.002;
    const uint Base = (uint)Light.Shadow.y;
    float Visibility = 1.0;
    bool bFound = false;
    [unroll]
    for (uint Level = 0; Level < 4; ++Level)
    {
        const uint Row = Level * 4;
        if (EvaluateClipLevel(
                Light.Clip[Row],
                Light.Clip[Row + 1],
                Light.Clip[Row + 2],
                Light.Clip[Row + 3],
                float(Base + Level),
                SamplePosition,
                Bias,
                UnitNormal,
                ToLight,
                Atlas,
                Pages,
                PointSampler,
                Visibility))
        {
            bFound = true;
            break;
        }
    }
    if (!bFound)
    {
        return 1.0;
    }

    return lerp(1.0, Visibility, DirectShadowFade(Light, WorldPosition, Camera));
}

void PointFaceAxes(int Face, out float3 Forward, out float3 Up)
{
    if (Face == 0)
    {
        Forward = float3(1.0, 0.0, 0.0);
        Up = float3(0.0, 1.0, 0.0);
    }
    else if (Face == 1)
    {
        Forward = float3(-1.0, 0.0, 0.0);
        Up = float3(0.0, 1.0, 0.0);
    }
    else if (Face == 2)
    {
        Forward = float3(0.0, 1.0, 0.0);
        Up = float3(0.0, 0.0, -1.0);
    }
    else if (Face == 3)
    {
        Forward = float3(0.0, -1.0, 0.0);
        Up = float3(0.0, 0.0, 1.0);
    }
    else if (Face == 4)
    {
        Forward = float3(0.0, 0.0, 1.0);
        Up = float3(0.0, 1.0, 0.0);
    }
    else
    {
        Forward = float3(0.0, 0.0, -1.0);
        Up = float3(0.0, 1.0, 0.0);
    }
}

int PointFaceIndex(float3 Direction)
{
    const float3 Absolute = abs(Direction);
    if (Absolute.x >= Absolute.y && Absolute.x >= Absolute.z)
    {
        return Direction.x >= 0.0 ? 0 : 1;
    }
    if (Absolute.y >= Absolute.z)
    {
        return Direction.y >= 0.0 ? 2 : 3;
    }
    return Direction.z >= 0.0 ? 4 : 5;
}

void PerspectiveFaceRows(
    float3 Eye,
    float FarPlane,
    float3 Forward,
    float3 Up,
    float TanHalf,
    out float4 Row0,
    out float4 Row1,
    out float4 Row2,
    out float4 Row3)
{
    const float3 F = normalize(Forward);
    const float3 S = normalize(cross(F, Up));
    const float3 U = cross(S, F);
    const float Scale = 1.0 / TanHalf;
    const float4 View0 = float4(S, -dot(S, Eye));
    const float4 View1 = float4(U, -dot(U, Eye));
    const float4 View2 = float4(-F, dot(F, Eye));
    const float NearPlane = 0.05;
    const float C = FarPlane / (NearPlane - FarPlane);
    const float D = -(FarPlane * NearPlane) / (FarPlane - NearPlane);
    Row0 = View0 * Scale;
    Row1 = View1 * Scale;
    Row2 = C * View2 + float4(0.0, 0.0, 0.0, D);
    Row3 = -View2;
}

void PointFaceRows(float3 Eye, float FarPlane, int Face, out float4 Row0, out float4 Row1, out float4 Row2, out float4 Row3)
{
    float3 Forward;
    float3 Up;
    PointFaceAxes(Face, Forward, Up);
    PerspectiveFaceRows(Eye, FarPlane, Forward, Up, 1.0, Row0, Row1, Row2, Row3);
}

float PointShadowVisibility(int LightIndex, float3 WorldPosition, float3 LightPosition, float Radius, float3 Normal)
{
    if (ShadowIndices.DirectMap == 0xffffffff || ShadowIndices.PageTable == 0xffffffff ||
        ShadowIndices.PageSampler == 0xffffffff)
    {
        return 1.0;
    }

    const float3 UnitNormal = normalize(Normal);
    const float3 ToLight = normalize(LightPosition - WorldPosition);
    const float3 SamplePosition = WorldPosition + (UnitNormal + ToLight) * Shadow.Settings.y;
    const float3 FromLight = SamplePosition - LightPosition;
    const int Face = PointFaceIndex(FromLight);
    const float FarPlane = max(Radius, 0.15);
    float4 Row0;
    float4 Row1;
    float4 Row2;
    float4 Row3;
    PointFaceRows(LightPosition, FarPlane, Face, Row0, Row1, Row2, Row3);
    const float Level = Shadow.Settings.z + float(LightIndex) * 6.0 + float(Face);
    const float Slope = 1.0 - saturate(dot(UnitNormal, ToLight));
    const float Bias = 0.0004 + Slope * 0.002;
    const Texture2D Atlas = LoadResourceDescriptor<Texture2D>(ShadowIndices.DirectMap);
    const Texture2D Pages = LoadResourceDescriptor<Texture2D>(ShadowIndices.PageTable);
    const SamplerState PointSampler = LoadSamplerDescriptor<SamplerState>(ShadowIndices.PageSampler);
    float Visibility = 1.0;
    if (EvaluateClipLevel(Row0, Row1, Row2, Row3, Level, SamplePosition, Bias, UnitNormal, ToLight, Atlas, Pages, PointSampler, Visibility))
    {
        return Visibility;
    }
    return 1.0;
}

float AreaShadowVisibility(
    int LightIndex,
    float3 WorldPosition,
    float3 LightPosition,
    float3 Forward,
    float3 Up,
    float FarPlane,
    float3 Normal)
{
    if (ShadowIndices.DirectMap == 0xffffffff || ShadowIndices.PageTable == 0xffffffff ||
        ShadowIndices.PageSampler == 0xffffffff)
    {
        return 1.0;
    }

    const float3 UnitNormal = normalize(Normal);
    const float3 ToLight = normalize(LightPosition - WorldPosition);
    const float3 SamplePosition = WorldPosition + (UnitNormal + ToLight) * Shadow.Settings.y;
    float4 Row0;
    float4 Row1;
    float4 Row2;
    float4 Row3;
    PerspectiveFaceRows(LightPosition, FarPlane, Forward, Up, tan(radians(60.0)), Row0, Row1, Row2, Row3);
    const float Level = Shadow.Settings.z + 24.0 + float(LightIndex);
    const float Slope = 1.0 - saturate(dot(UnitNormal, ToLight));
    const float Bias = 0.0004 + Slope * 0.002;
    const Texture2D Atlas = LoadResourceDescriptor<Texture2D>(ShadowIndices.DirectMap);
    const Texture2D Pages = LoadResourceDescriptor<Texture2D>(ShadowIndices.PageTable);
    const SamplerState PointSampler = LoadSamplerDescriptor<SamplerState>(ShadowIndices.PageSampler);
    float Visibility = 1.0;
    if (EvaluateClipLevel(Row0, Row1, Row2, Row3, Level, SamplePosition, Bias, UnitNormal, ToLight, Atlas, Pages, PointSampler, Visibility))
    {
        return Visibility;
    }
    return 1.0;
}
