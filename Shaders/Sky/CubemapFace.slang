float3 CubemapFaceDirection(uint FaceIndex, float2 Pixel, float2 Size)
{
    const float2 St = (Pixel + 0.5) / Size * 2.0 - 1.0;
    const float Sc = St.x;
    const float Tc = St.y;
    if (FaceIndex == 0)
    {
        return normalize(float3(1.0, -Tc, -Sc));
    }
    if (FaceIndex == 1)
    {
        return normalize(float3(-1.0, -Tc, Sc));
    }
    if (FaceIndex == 2)
    {
        return normalize(float3(Sc, 1.0, Tc));
    }
    if (FaceIndex == 3)
    {
        return normalize(float3(Sc, -1.0, -Tc));
    }
    if (FaceIndex == 4)
    {
        return normalize(float3(Sc, -Tc, 1.0));
    }
    return normalize(float3(-Sc, -Tc, -1.0));
}
