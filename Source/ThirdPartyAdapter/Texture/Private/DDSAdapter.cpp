#include "ThirdPartyAdapter/Texture/Public/DDSAdapter.h"

#include <ddspp.h>

#include <cstring>
#include <filesystem>
#include <fstream>
#include <vector>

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

        float HalfToFloat(uint16 Half)
        {
            const uint32 Sign = static_cast<uint32>(Half & 0x8000U) << 16;
            const uint32 Exponent = (Half & 0x7C00U) >> 10;
            uint32 Mantissa = Half & 0x03FFU;
            uint32 Bits = 0;
            if (Exponent == 0)
            {
                if (Mantissa == 0)
                {
                    Bits = Sign;
                }
                else
                {
                    uint32 ShiftedExponent = 127U - 15U + 1U;
                    while ((Mantissa & 0x0400U) == 0)
                    {
                        Mantissa <<= 1;
                        --ShiftedExponent;
                    }
                    Mantissa &= 0x03FFU;
                    Bits = Sign | (ShiftedExponent << 23) | (Mantissa << 13);
                }
            }
            else if (Exponent == 31)
            {
                Bits = Sign | 0x7F800000U | (Mantissa << 13);
            }
            else
            {
                Bits = Sign | ((Exponent + (127U - 15U)) << 23) | (Mantissa << 13);
            }

            float Value = 0.0F;
            std::memcpy(&Value, &Bits, sizeof(Value));
            return Value;
        }

        uint8 Quantize(float Value)
        {
            if (!(Value > 0.0F))
            {
                return 0;
            }
            if (Value >= 1.0F)
            {
                return 255;
            }
            return static_cast<uint8>(Value * 255.0F + 0.5F);
        }

        bool ReadFile(const char* Path, std::vector<uint8>& Bytes, std::string* ErrorMessage)
        {
            const std::filesystem::path FilePath(Path);
            std::ifstream Input(FilePath, std::ios::binary);
            if (!Input)
            {
                SetError(ErrorMessage, "Unable to open DDS texture " + FilePath.generic_string());
                return false;
            }

            Input.seekg(0, std::ios::end);
            const std::streamoff Size = Input.tellg();
            if (Size < 128)
            {
                SetError(ErrorMessage, "DDS texture is too small: " + FilePath.generic_string());
                return false;
            }
            Input.seekg(0, std::ios::beg);
            Bytes.resize(static_cast<size_t>(Size));
            Input.read(reinterpret_cast<char*>(Bytes.data()), Size);
            if (!Input)
            {
                SetError(ErrorMessage, "Unable to read DDS texture " + FilePath.generic_string());
                return false;
            }
            return true;
        }

        void ConvertRgba8(uint8* Destination, const uint8* Slice, uint32 Width, uint32 Height, uint32 RowPitch, bool bSwapRedBlue)
        {
            for (uint32 Y = 0; Y < Height; ++Y)
            {
                const uint8* Row = Slice + static_cast<size_t>(Y) * RowPitch;
                uint8* Out = Destination + static_cast<size_t>(Y) * Width * 4;
                for (uint32 X = 0; X < Width; ++X)
                {
                    const uint8* Pixel = Row + static_cast<size_t>(X) * 4;
                    Out[0] = bSwapRedBlue ? Pixel[2] : Pixel[0];
                    Out[1] = Pixel[1];
                    Out[2] = bSwapRedBlue ? Pixel[0] : Pixel[2];
                    Out[3] = Pixel[3];
                    Out += 4;
                }
            }
        }

        void ConvertRgba16Unorm(uint8* Destination, const uint8* Slice, uint32 Width, uint32 Height, uint32 RowPitch)
        {
            for (uint32 Y = 0; Y < Height; ++Y)
            {
                const uint8* Row = Slice + static_cast<size_t>(Y) * RowPitch;
                uint8* Out = Destination + static_cast<size_t>(Y) * Width * 4;
                for (uint32 X = 0; X < Width; ++X)
                {
                    const uint8* Pixel = Row + static_cast<size_t>(X) * 8;
                    for (uint32 Channel = 0; Channel < 4; ++Channel)
                    {
                        uint16 Value = 0;
                        std::memcpy(&Value, Pixel + Channel * 2, sizeof(Value));
                        Out[Channel] = static_cast<uint8>((static_cast<uint32>(Value) * 255U + 32767U) / 65535U);
                    }
                    Out += 4;
                }
            }
        }

        void ConvertRgba16Float(uint8* Destination, const uint8* Slice, uint32 Width, uint32 Height, uint32 RowPitch)
        {
            for (uint32 Y = 0; Y < Height; ++Y)
            {
                const uint8* Row = Slice + static_cast<size_t>(Y) * RowPitch;
                uint8* Out = Destination + static_cast<size_t>(Y) * Width * 4;
                for (uint32 X = 0; X < Width; ++X)
                {
                    const uint8* Pixel = Row + static_cast<size_t>(X) * 8;
                    for (uint32 Channel = 0; Channel < 4; ++Channel)
                    {
                        uint16 Value = 0;
                        std::memcpy(&Value, Pixel + Channel * 2, sizeof(Value));
                        Out[Channel] = Quantize(HalfToFloat(Value));
                    }
                    Out += 4;
                }
            }
        }

        void ConvertRgba32Float(uint8* Destination, const uint8* Slice, uint32 Width, uint32 Height, uint32 RowPitch)
        {
            for (uint32 Y = 0; Y < Height; ++Y)
            {
                const uint8* Row = Slice + static_cast<size_t>(Y) * RowPitch;
                uint8* Out = Destination + static_cast<size_t>(Y) * Width * 4;
                for (uint32 X = 0; X < Width; ++X)
                {
                    const uint8* Pixel = Row + static_cast<size_t>(X) * 16;
                    for (uint32 Channel = 0; Channel < 4; ++Channel)
                    {
                        float Value = 0.0F;
                        std::memcpy(&Value, Pixel + Channel * 4, sizeof(Value));
                        Out[Channel] = Quantize(Value);
                    }
                    Out += 4;
                }
            }
        }
    }

    bool DDSAdapter::Load(const char* Path, DDSImage& Image, std::string* ErrorMessage)
    {
        Image = {};
        if (Path == nullptr || Path[0] == '\0')
        {
            SetError(ErrorMessage, "DDS texture path is empty");
            return false;
        }

        std::vector<uint8> File;
        if (!ReadFile(Path, File, ErrorMessage))
        {
            return false;
        }

        const uint8* Data = File.data();
        std::vector<uint8> Padded;
        if (File.size() < 148)
        {
            Padded = File;
            Padded.resize(148, 0);
            Data = Padded.data();
        }

        ddspp::Descriptor Description{};
        if (ddspp::decode_header(Data, Description) != ddspp::Success)
        {
            SetError(ErrorMessage, std::string("DDS header is invalid: ") + Path);
            return false;
        }
        if (Description.compressed || Description.type == ddspp::Cubemap || Description.type == ddspp::Texture1D || Description.arraySize > 1)
        {
            SetError(ErrorMessage, std::string("DDS texture must be an uncompressed 2D image or 3D volume: ") + Path);
            return false;
        }
        if (Description.width == 0 || Description.height == 0 || Description.depth == 0)
        {
            SetError(ErrorMessage, std::string("DDS texture has an empty size: ") + Path);
            return false;
        }

        const uint32 BytesPerPixel = Description.bitsPerPixelOrBlock / 8;
        if (BytesPerPixel == 0 || Description.rowPitch < Description.width * BytesPerPixel)
        {
            SetError(ErrorMessage, std::string("DDS texture has an unsupported layout: ") + Path);
            return false;
        }

        const uint64 ImageBytes = static_cast<uint64>(Description.headerSize) + static_cast<uint64>(Description.depthPitch) * Description.depth;
        if (ImageBytes > File.size())
        {
            SetError(ErrorMessage, std::string("DDS texture is truncated: ") + Path);
            return false;
        }

        const size_t SlicePixels = static_cast<size_t>(Description.width) * Description.height;
        if (Description.height != 0 && Description.width > (static_cast<size_t>(-1) / Description.height))
        {
            SetError(ErrorMessage, std::string("DDS texture is too large: ") + Path);
            return false;
        }
        if (Description.depth > (static_cast<size_t>(-1) / SlicePixels) || (static_cast<size_t>(-1) / 4) < SlicePixels * Description.depth)
        {
            SetError(ErrorMessage, std::string("DDS texture is too large: ") + Path);
            return false;
        }

        Image.Width = Description.width;
        Image.Height = Description.height;
        Image.Depth = Description.depth;
        Image.bSrgb = Description.srgb;
        Image.Pixels.resize(SlicePixels * Description.depth * 4);

        const bool bSwapRedBlue = Description.format == ddspp::B8G8R8A8_UNORM || Description.format == ddspp::B8G8R8A8_UNORM_SRGB || Description.format == ddspp::B8G8R8X8_UNORM || Description.format == ddspp::B8G8R8X8_UNORM_SRGB;
        for (uint32 Slice = 0; Slice < Description.depth; ++Slice)
        {
            const uint8* Source = Data + Description.headerSize + static_cast<size_t>(Slice) * Description.depthPitch;
            uint8* Destination = Image.Pixels.data() + static_cast<size_t>(Slice) * SlicePixels * 4;
            switch (Description.format)
            {
                case ddspp::R8G8B8A8_UNORM:
                case ddspp::R8G8B8A8_UNORM_SRGB:
                case ddspp::B8G8R8A8_UNORM:
                case ddspp::B8G8R8A8_UNORM_SRGB:
                case ddspp::B8G8R8X8_UNORM:
                case ddspp::B8G8R8X8_UNORM_SRGB:
                    ConvertRgba8(Destination, Source, Description.width, Description.height, Description.rowPitch, bSwapRedBlue);
                    break;
                case ddspp::R16G16B16A16_UNORM:
                    ConvertRgba16Unorm(Destination, Source, Description.width, Description.height, Description.rowPitch);
                    break;
                case ddspp::R16G16B16A16_FLOAT:
                    ConvertRgba16Float(Destination, Source, Description.width, Description.height, Description.rowPitch);
                    break;
                case ddspp::R32G32B32A32_FLOAT:
                    ConvertRgba32Float(Destination, Source, Description.width, Description.height, Description.rowPitch);
                    break;
                default:
                    Image = {};
                    SetError(ErrorMessage, std::string("DDS texture format is unsupported: ") + Path);
                    return false;
            }
        }

        return true;
    }
}
