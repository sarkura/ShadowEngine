#include "Framework/Asset/Public/CloudMaps.h"

#include "ThirdPartyAdapter/Texture/Public/DDSAdapter.h"

namespace ShadowEngine
{
    namespace
    {
        void SetError(std::string* ErrorMessage, const std::string& Message)
        {
            if (ErrorMessage != nullptr)
            {
                *ErrorMessage = Message;
            }
        }

        void WriteTexel(std::vector<uint8>& Pixels, uint32 Width, uint32 X, uint32 Y, const uint8* Texel)
        {
            const size_t Index = (static_cast<size_t>(Y) * Width + X) * 4;
            Pixels[Index] = Texel[0];
            Pixels[Index + 1] = Texel[1];
            Pixels[Index + 2] = Texel[2];
            Pixels[Index + 3] = Texel[3];
        }

        bool PackVolume(const DDSImage& Source, CloudImage& Atlas, CloudVolumeLayout& Layout, std::string* ErrorMessage)
        {
            const size_t SlicePixels = static_cast<size_t>(Source.Width) * Source.Height;
            if (Source.Width == 0 || Source.Height == 0 || Source.Depth == 0 ||
                Source.Pixels.size() < SlicePixels * Source.Depth * 4)
            {
                SetError(ErrorMessage, "Cloud shape texture has no volume");
                return false;
            }

            uint32 Columns = 1;
            while (static_cast<uint64>(Columns) * Columns < Source.Depth)
            {
                ++Columns;
            }
            const uint32 Rows = (Source.Depth + Columns - 1) / Columns;
            const uint32 Pad = 1;
            const uint32 CellWidth = Source.Width + Pad * 2;
            const uint32 CellHeight = Source.Height + Pad * 2;
            const uint64 AtlasWidth = static_cast<uint64>(Columns) * CellWidth;
            const uint64 AtlasHeight = static_cast<uint64>(Rows) * CellHeight;
            if (AtlasWidth > 16384 || AtlasHeight > 16384 || AtlasWidth * AtlasHeight * 4 > Source.Pixels.max_size())
            {
                SetError(ErrorMessage, "Cloud shape atlas is too large");
                return false;
            }

            Atlas.Width = static_cast<uint32>(AtlasWidth);
            Atlas.Height = static_cast<uint32>(AtlasHeight);
            Atlas.Pixels.assign(static_cast<size_t>(Atlas.Width) * Atlas.Height * 4, 0);
            Layout.Columns = Columns;
            Layout.Rows = Rows;
            Layout.Depth = Source.Depth;
            Layout.SliceWidth = Source.Width;
            Layout.SliceHeight = Source.Height;
            Layout.Pad = Pad;

            for (uint32 Slice = 0; Slice < Source.Depth; ++Slice)
            {
                const size_t SliceOffset = static_cast<size_t>(Slice) * SlicePixels * 4;
                const uint32 Column = Slice % Columns;
                const uint32 Row = Slice / Columns;
                const uint32 OriginX = Column * CellWidth;
                const uint32 OriginY = Row * CellHeight;
                for (uint32 Y = 0; Y < Source.Height; ++Y)
                {
                    for (uint32 X = 0; X < Source.Width; ++X)
                    {
                        const uint8* Texel = Source.Pixels.data() + SliceOffset + (static_cast<size_t>(Y) * Source.Width + X) * 4;
                        WriteTexel(Atlas.Pixels, Atlas.Width, OriginX + Pad + X, OriginY + Pad + Y, Texel);
                    }
                }

                for (uint32 Y = 0; Y < Source.Height; ++Y)
                {
                    const uint8* Left = Source.Pixels.data() + SliceOffset + (static_cast<size_t>(Y) * Source.Width + (Source.Width - 1)) * 4;
                    const uint8* Right = Source.Pixels.data() + SliceOffset + static_cast<size_t>(Y) * Source.Width * 4;
                    WriteTexel(Atlas.Pixels, Atlas.Width, OriginX, OriginY + Pad + Y, Left);
                    WriteTexel(Atlas.Pixels, Atlas.Width, OriginX + Pad + Source.Width, OriginY + Pad + Y, Right);
                }
                for (uint32 X = 0; X < Source.Width; ++X)
                {
                    const uint8* Top = Source.Pixels.data() + SliceOffset + (static_cast<size_t>(Source.Height - 1) * Source.Width + X) * 4;
                    const uint8* Bottom = Source.Pixels.data() + SliceOffset + static_cast<size_t>(X) * 4;
                    WriteTexel(Atlas.Pixels, Atlas.Width, OriginX + Pad + X, OriginY, Top);
                    WriteTexel(Atlas.Pixels, Atlas.Width, OriginX + Pad + X, OriginY + Pad + Source.Height, Bottom);
                }

                const uint8* TopLeft = Source.Pixels.data() + SliceOffset + (static_cast<size_t>(Source.Height - 1) * Source.Width + (Source.Width - 1)) * 4;
                const uint8* TopRight = Source.Pixels.data() + SliceOffset + static_cast<size_t>(Source.Height - 1) * Source.Width * 4;
                const uint8* BottomLeft = Source.Pixels.data() + SliceOffset + static_cast<size_t>(Source.Width - 1) * 4;
                const uint8* BottomRight = Source.Pixels.data() + SliceOffset;
                WriteTexel(Atlas.Pixels, Atlas.Width, OriginX, OriginY, TopLeft);
                WriteTexel(Atlas.Pixels, Atlas.Width, OriginX + Pad + Source.Width, OriginY, TopRight);
                WriteTexel(Atlas.Pixels, Atlas.Width, OriginX, OriginY + Pad + Source.Height, BottomLeft);
                WriteTexel(Atlas.Pixels, Atlas.Width, OriginX + Pad + Source.Width, OriginY + Pad + Source.Height, BottomRight);
            }

            return true;
        }

        bool LoadFlat(const char* Path, const char* Label, CloudImage& Image, std::string* ErrorMessage)
        {
            DDSImage Decoded;
            if (!DDSAdapter::Load(Path, Decoded, ErrorMessage))
            {
                return false;
            }
            if (Decoded.Depth != 1)
            {
                SetError(ErrorMessage, std::string(Label) + " must be a 2D texture: " + Path);
                return false;
            }

            Image.Width = Decoded.Width;
            Image.Height = Decoded.Height;
            Image.Pixels = std::move(Decoded.Pixels);
            return true;
        }
    }

    bool LoadCloudMaps(
        const char* ShapePath,
        const char* PatternPath,
        const char* ProfilePath,
        CloudMapSet& Maps,
        std::string* ErrorMessage)
    {
        Maps = {};
        DDSImage Shape;
        if (!DDSAdapter::Load(ShapePath, Shape, ErrorMessage))
        {
            return false;
        }
        if (!PackVolume(Shape, Maps.Shape, Maps.Volume, ErrorMessage))
        {
            return false;
        }
        if (!LoadFlat(PatternPath, "Cloud pattern", Maps.Pattern, ErrorMessage) ||
            !LoadFlat(ProfilePath, "Cloud profile", Maps.Profile, ErrorMessage))
        {
            Maps = {};
            return false;
        }
        return true;
    }
}
