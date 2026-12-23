#pragma once
#include <vector>
#include <string>

namespace ShadowEngine
{
    namespace EngineSetting
    {
        struct ViewportSetting
        {
            int Width = 0;
            int Height = 0;
            int AspectWidth = 0;
            int AspectHeight = 0;
            float FOV = 0.0F;
            float NearPlane = 0.0F;
            float FarPlane = 0.0F;
            std::vector<float> BackgroundColor;
            std::string ClearFlags;
        };

        struct MovementSetting
        {
            float ForwardSpeed = 0.0F;
            float RightSpeed = 0.0F;
            float UpSpeed = 0.0F;
            float DownSpeed = 0.0F;
            float YawSpeed = 0.0F;
            float PitchSpeed = 0.0F;
        };
    }

    namespace RenderSetting
    {
        struct RHISetting
        {
            std::string Renderer;
            std::string DefaultMaterial;
            std::string Backend;
            bool bVSync = true;
            bool bDebugLayer = false;
            int BackBufferCount = 2;
        };
    }

    namespace SceneSetting
    {
        struct Transform
        {
            std::vector<float> Translation;
            std::vector<float> Rotation;
            std::vector<float> Scale;
        };

        struct MeshInstance
        {
            Transform Transform;
        };

        struct Mesh
        {
            std::string Path;
            std::vector<MeshInstance> Instances;
        };

        struct Setting
        {
            std::vector<Mesh> Meshes;
        };
    }

    namespace EnvironmentSetting
    {
        enum class LightType
        {
            Direct,
            Point,
            Area,
            Sky
        };

        struct Light
        {
            LightType Type = LightType::Direct;
            std::vector<float> Direction;
            std::vector<float> Position;
            std::vector<float> Color;
            float Intensity = 0.0F;
            float Radius = 0.0F;
            float Width = 0.0F;
            float Height = 0.0F;
            bool bAtmosphere = true;
            bool bCastShadow = true;
            int Index = 0;
        };

        struct Setting
        {
            std::vector<Light> Lights;
        };
    }

    namespace GlobalTextureSetting
    {
        enum class SkySource
        {
            Hdr,
            Procedural
        };

        struct Setting
        {
            std::string EnvironmentMap;
            SkySource Source = SkySource::Hdr;
            int FaceSize = 512;
            std::vector<float> Rayleigh;
            float Mie = 0.0F;
            float MieAbsorption = 0.0F;
            float RayleighHeight = 0.0F;
            float MieHeight = 0.0F;
            float MieG = 0.0F;
            float PlanetRadius = 0.0F;
            float AtmosphereRadius = 0.0F;
            float ViewerHeight = 0.0F;
            float SunRadius = 0.0F;
            int ViewSteps = 0;
            int LightSteps = 0;
            float CloudCoverage = 0.0F;
            float CloudAltitude = 0.0F;
            float CloudThickness = 0.0F;
            float CloudDensity = 0.0F;
            float CloudShapeScale = 0.0F;
            float CloudPatternScale = 0.0F;
            float CloudThreshold = 0.0F;
            float CloudOffset = 0.0F;
            std::string CloudShape;
            std::string CloudPattern;
            std::string CloudProfile;
            float FogDensity = 0.0F;
            float FogHeight = 0.0F;
            float FogMaxOpacity = 0.0F;
            std::vector<float> FogColor;
        };
    }
}
