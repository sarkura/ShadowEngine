#pragma once

#include "Framework/Common/Public/Types.h"

#include <string>
#include <vector>

namespace ShadowEngine
{
    struct CloudImage
    {
        uint32 Width = 0;
        uint32 Height = 0;
        std::vector<uint8> Pixels;
    };

    struct CloudVolumeLayout
    {
        uint32 Columns = 0;
        uint32 Rows = 0;
        uint32 Depth = 0;
        uint32 SliceWidth = 0;
        uint32 SliceHeight = 0;
        uint32 Pad = 0;
    };

    struct CloudMapSet
    {
        CloudImage Shape;
        CloudImage Pattern;
        CloudImage Profile;
        CloudVolumeLayout Volume;
    };

    bool LoadCloudMaps(
        const char* ShapePath,
        const char* PatternPath,
        const char* ProfilePath,
        CloudMapSet& Maps,
        std::string* ErrorMessage);
}
