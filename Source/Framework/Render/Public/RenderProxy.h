#pragma once

#include "Framework/AssetCore/Public/AssetHandle.h"
#include "Framework/Material/Public/MaterialHandle.h"

#include <vector>

namespace ShadowEngine
{
    class Scene;

    struct MeshRenderProxy
    {
        MeshHandle Mesh;
        float World[16] = {};
        float NormalMatrix[16] = {};
        std::vector<MaterialInstanceHandle> Materials;
    };

    struct DirectLightRenderProxy
    {
        float Direction[3] = {0.0F, -1.0F, 0.0F};
        float Color[3] = {1.0F, 1.0F, 1.0F};
        float Intensity = 1.0F;
        bool bAtmosphere = true;
        bool bCastShadow = true;
        int Index = 0;
    };

    struct GpuDirectLight
    {
        float Direction[4] = {};
        float Color[4] = {};
        float Shadow[4] = {};
        float Clip[16][4] = {};
    };

    struct PointLightRenderProxy
    {
        float Position[3] = {0.0F, 2.0F, 0.0F};
        float Radius = 8.0F;
        float Color[3] = {1.0F, 1.0F, 1.0F};
        float Intensity = 1.0F;
        bool bCastShadow = true;
        int Index = 0;
    };

    struct AreaLightRenderProxy
    {
        float Position[3] = {0.0F, 4.0F, 0.0F};
        float Radius = 8.0F;
        float Direction[3] = {0.0F, -1.0F, 0.0F};
        float Width = 1.0F;
        float Tangent[3] = {1.0F, 0.0F, 0.0F};
        float Height = 1.0F;
        float Color[3] = {1.0F, 1.0F, 1.0F};
        float Intensity = 1.0F;
        bool bCastShadow = true;
        int Index = 0;
    };

    struct SkyLightRenderProxy
    {
        float Color[3] = {0.5F, 0.6F, 0.8F};
        float Intensity = 0.2F;
    };

    struct RenderProxy
    {
        std::vector<MeshRenderProxy> Meshes;
        std::vector<DirectLightRenderProxy> DirectLights;
        std::vector<PointLightRenderProxy> PointLights;
        std::vector<AreaLightRenderProxy> AreaLights;
        SkyLightRenderProxy SkyLight;
        bool bHasSkyLight = false;
    };

    void SyncRenderProxy(const Scene& InScene, RenderProxy& Out);
}
