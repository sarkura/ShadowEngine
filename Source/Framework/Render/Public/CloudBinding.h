#pragma once

#include "Framework/Common/Public/Types.h"

namespace ShadowEngine
{
    struct CloudGpuBinding
    {
        uint32 Maps[4] = {};
        uint32 Volume[4] = {};
        float Atlas[4] = {};
    };
}
