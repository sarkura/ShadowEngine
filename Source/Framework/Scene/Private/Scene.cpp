#include "Framework/Scene/Public/Scene.h"

namespace ShadowEngine
{
    Entity& Scene::CreateEntity()
    {
        Entities.emplace_back();
        return Entities.back();
    }

    DirectLight& Scene::CreateDirectLight()
    {
        DirectLights.emplace_back();
        return DirectLights.back();
    }

    PointLight& Scene::CreatePointLight()
    {
        PointLights.emplace_back();
        return PointLights.back();
    }

    AreaLight& Scene::CreateAreaLight()
    {
        AreaLights.emplace_back();
        return AreaLights.back();
    }

    bool Scene::CreateSkyLight()
    {
        if (bHasSkyLight)
        {
            return false;
        }

        SkyLight = {};
        bHasSkyLight = true;
        return true;
    }

    const std::deque<Entity>& Scene::GetEntities() const
    {
        return Entities;
    }

    bool Scene::HasDirectLight() const
    {
        return !DirectLights.empty();
    }

    const std::vector<DirectLight>& Scene::GetDirectLights() const
    {
        return DirectLights;
    }

    const std::deque<PointLight>& Scene::GetPointLights() const
    {
        return PointLights;
    }

    const std::deque<AreaLight>& Scene::GetAreaLights() const
    {
        return AreaLights;
    }

    bool Scene::HasSkyLight() const
    {
        return bHasSkyLight;
    }

    const SkyLight& Scene::GetSkyLight() const
    {
        return SkyLight;
    }

    SkyLight& Scene::GetSkyLight()
    {
        return SkyLight;
    }
}
