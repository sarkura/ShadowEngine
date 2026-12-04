#pragma once

#include "Framework/Common/Public/NonCopyable.h"
#include "Framework/Config/Public/ConfigSetting.h"
#include "Framework/Render/Public/CloudBinding.h"

#include <memory>
#include <string>

namespace ShadowEngine
{
    class RHIDevice;
    class RHISampler;
    class RHITexture;

    class CloudField final : public NonCopyable
    {
        public:
            bool Ensure(
                RHIDevice& Device,
                const GlobalTextureSetting::Setting& Sky,
                std::string* ErrorMessage);
            void Reset();

            [[nodiscard]] const CloudGpuBinding& GetBinding() const
            {
                return Binding;
            }

        private:
            CloudGpuBinding Binding{};
            std::unique_ptr<RHITexture> Shape;
            std::unique_ptr<RHITexture> Pattern;
            std::unique_ptr<RHITexture> Profile;
            std::unique_ptr<RHISampler> Sampler;
            bool bReady = false;
    };
}
