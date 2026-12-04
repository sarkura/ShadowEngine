#pragma once

#include "Framework/Common/Public/Types.h"

#include <string>
#include <vector>

namespace ShadowEngine
{
    struct DDSImage
    {
        uint32 Width = 0;
        uint32 Height = 0;
        uint32 Depth = 0;
        bool bSrgb = false;
        std::vector<uint8> Pixels;
    };

    class DDSAdapter final
    {
        public:
            static bool Load(const char* Path, DDSImage& Image, std::string* ErrorMessage);
    };
}
