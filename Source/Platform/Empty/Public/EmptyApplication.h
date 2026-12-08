#pragma once

#include "Framework/Engine/Public/BaseApplication.h"

namespace ShadowEngine
{
    class EmptyApplication final : public BaseApplication
    {
        public:
            EmptyApplication();
            ~EmptyApplication() override;

            int Initialize() override;
    };
}
