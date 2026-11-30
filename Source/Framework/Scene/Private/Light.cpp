#include "Framework/Scene/Public/Light.h"

#include <cmath>

namespace ShadowEngine
{
    void DirectLight::SetDirection(float X, float Y, float Z)
    {
        const float Length = std::sqrt(X * X + Y * Y + Z * Z);
        if (Length <= 0.0001F)
        {
            DirectionX = 0.0F;
            DirectionY = -1.0F;
            DirectionZ = 0.0F;
            return;
        }

        DirectionX = X / Length;
        DirectionY = Y / Length;
        DirectionZ = Z / Length;
    }

    void DirectLight::SetColor(float R, float G, float B)
    {
        ColorR = R;
        ColorG = G;
        ColorB = B;
    }

    void DirectLight::SetIntensity(float InIntensity)
    {
        Intensity = InIntensity;
    }

    void DirectLight::SetAtmosphere(bool bInAtmosphere)
    {
        bAtmosphere = bInAtmosphere;
    }

    void DirectLight::SetCastShadow(bool bInCastShadow)
    {
        bCastShadow = bInCastShadow;
    }

    void DirectLight::GetDirection(float Out[3]) const
    {
        Out[0] = DirectionX;
        Out[1] = DirectionY;
        Out[2] = DirectionZ;
    }

    void DirectLight::GetColor(float Out[3]) const
    {
        Out[0] = ColorR;
        Out[1] = ColorG;
        Out[2] = ColorB;
    }

    float DirectLight::GetIntensity() const
    {
        return Intensity;
    }

    bool DirectLight::GetAtmosphere() const
    {
        return bAtmosphere;
    }

    bool DirectLight::GetCastShadow() const
    {
        return bCastShadow;
    }

    void DirectLight::SetIndex(int InIndex)
    {
        Index = InIndex;
    }

    int DirectLight::GetIndex() const
    {
        return Index;
    }

    void PointLight::SetPosition(float X, float Y, float Z)
    {
        PositionX = X;
        PositionY = Y;
        PositionZ = Z;
    }

    void PointLight::SetColor(float R, float G, float B)
    {
        ColorR = R;
        ColorG = G;
        ColorB = B;
    }

    void PointLight::SetIntensity(float InIntensity)
    {
        Intensity = InIntensity;
    }

    void PointLight::SetRadius(float InRadius)
    {
        Radius = InRadius > 0.0001F ? InRadius : 0.0001F;
    }

    void PointLight::SetCastShadow(bool bInCastShadow)
    {
        bCastShadow = bInCastShadow;
    }

    void PointLight::GetPosition(float Out[3]) const
    {
        Out[0] = PositionX;
        Out[1] = PositionY;
        Out[2] = PositionZ;
    }

    void PointLight::GetColor(float Out[3]) const
    {
        Out[0] = ColorR;
        Out[1] = ColorG;
        Out[2] = ColorB;
    }

    float PointLight::GetIntensity() const
    {
        return Intensity;
    }

    float PointLight::GetRadius() const
    {
        return Radius;
    }

    bool PointLight::GetCastShadow() const
    {
        return bCastShadow;
    }

    void PointLight::SetIndex(int InIndex)
    {
        Index = InIndex;
    }

    int PointLight::GetIndex() const
    {
        return Index;
    }

    void AreaLight::SetPosition(float X, float Y, float Z)
    {
        PositionX = X;
        PositionY = Y;
        PositionZ = Z;
    }

    void AreaLight::SetDirection(float X, float Y, float Z)
    {
        const float Length = std::sqrt(X * X + Y * Y + Z * Z);
        if (Length <= 0.0001F)
        {
            DirectionX = 0.0F;
            DirectionY = -1.0F;
            DirectionZ = 0.0F;
            return;
        }

        DirectionX = X / Length;
        DirectionY = Y / Length;
        DirectionZ = Z / Length;
    }

    void AreaLight::SetColor(float R, float G, float B)
    {
        ColorR = R;
        ColorG = G;
        ColorB = B;
    }

    void AreaLight::SetIntensity(float InIntensity)
    {
        Intensity = InIntensity;
    }

    void AreaLight::SetRadius(float InRadius)
    {
        Radius = InRadius > 0.0001F ? InRadius : 0.0001F;
    }

    void AreaLight::SetCastShadow(bool bInCastShadow)
    {
        bCastShadow = bInCastShadow;
    }

    void AreaLight::SetSize(float InWidth, float InHeight)
    {
        Width = InWidth > 0.0001F ? InWidth : 0.0001F;
        Height = InHeight > 0.0001F ? InHeight : 0.0001F;
    }

    void AreaLight::GetPosition(float Out[3]) const
    {
        Out[0] = PositionX;
        Out[1] = PositionY;
        Out[2] = PositionZ;
    }

    void AreaLight::GetDirection(float Out[3]) const
    {
        Out[0] = DirectionX;
        Out[1] = DirectionY;
        Out[2] = DirectionZ;
    }

    void AreaLight::GetColor(float Out[3]) const
    {
        Out[0] = ColorR;
        Out[1] = ColorG;
        Out[2] = ColorB;
    }

    float AreaLight::GetIntensity() const
    {
        return Intensity;
    }

    float AreaLight::GetRadius() const
    {
        return Radius;
    }

    float AreaLight::GetWidth() const
    {
        return Width;
    }

    float AreaLight::GetHeight() const
    {
        return Height;
    }

    bool AreaLight::GetCastShadow() const
    {
        return bCastShadow;
    }

    void AreaLight::SetIndex(int InIndex)
    {
        Index = InIndex;
    }

    int AreaLight::GetIndex() const
    {
        return Index;
    }

    void SkyLight::SetColor(float R, float G, float B)
    {
        ColorR = R;
        ColorG = G;
        ColorB = B;
    }

    void SkyLight::SetIntensity(float InIntensity)
    {
        Intensity = InIntensity;
    }

    void SkyLight::GetColor(float Out[3]) const
    {
        Out[0] = ColorR;
        Out[1] = ColorG;
        Out[2] = ColorB;
    }

    float SkyLight::GetIntensity() const
    {
        return Intensity;
    }
}
