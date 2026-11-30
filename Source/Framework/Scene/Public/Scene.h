#pragma once

#include "Framework/Common/Public/NonCopyable.h"
#include "Framework/Scene/Public/Entity.h"
#include "Framework/Scene/Public/Light.h"

#include <deque>
#include <vector>

namespace ShadowEngine
{
    class Scene final : public NonCopyable
    {
        public:
            Entity& CreateEntity();
            DirectLight& CreateDirectLight();
            PointLight& CreatePointLight();
            AreaLight& CreateAreaLight();
            [[nodiscard]] bool CreateSkyLight();

            [[nodiscard]] const std::deque<Entity>& GetEntities() const;
            [[nodiscard]] bool HasDirectLight() const;
            [[nodiscard]] const std::vector<DirectLight>& GetDirectLights() const;
            [[nodiscard]] const std::deque<PointLight>& GetPointLights() const;
            [[nodiscard]] const std::deque<AreaLight>& GetAreaLights() const;
            [[nodiscard]] bool HasSkyLight() const;
            [[nodiscard]] const SkyLight& GetSkyLight() const;
            [[nodiscard]] SkyLight& GetSkyLight();

        private:
            std::deque<Entity> Entities;
            std::vector<DirectLight> DirectLights;
            std::deque<PointLight> PointLights;
            std::deque<AreaLight> AreaLights;
            SkyLight SkyLight;
            bool bHasSkyLight = false;
    };
}
