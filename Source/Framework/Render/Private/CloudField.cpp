#include "Framework/Render/Public/CloudField.h"

#include "Framework/Asset/Public/CloudMaps.h"
#include "Framework/RHI/Public/RHIDefinitions.h"
#include "Framework/RHI/Public/RHIDevice.h"
#include "Framework/RHI/Public/RHISampler.h"
#include "Framework/RHI/Public/RHITexture.h"

#include <span>

namespace ShadowEngine
{
    namespace
    {
        bool UploadImage(
            RHIDevice& Device,
            const CloudImage& Image,
            std::unique_ptr<RHITexture>& Texture,
            uint32& Descriptor,
            std::string* ErrorMessage)
        {
            if (Image.Pixels.size() > 0xffffffffu)
            {
                if (ErrorMessage != nullptr)
                {
                    *ErrorMessage = "Cloud texture is too large to upload";
                }
                return false;
            }

            RHITextureMipDesc Mip;
            Mip.Width = Image.Width;
            Mip.Height = Image.Height;
            Mip.Pixels = Image.Pixels.data();
            Mip.Size = static_cast<uint32>(Image.Pixels.size());
            RHITextureDesc Desc;
            Desc.Format = ERHIFormat::R8G8B8A8_UNorm;
            Desc.Mips = std::span<const RHITextureMipDesc>(&Mip, 1);
            Texture = Device.CreateTexture(Desc, ErrorMessage);
            return Texture != nullptr && Device.CreateShaderResourceView(*Texture, Descriptor, ErrorMessage);
        }
    }

    bool CloudField::Ensure(
        RHIDevice& Device,
        const GlobalTextureSetting::Setting& Sky,
        std::string* ErrorMessage)
    {
        if (bReady)
        {
            return true;
        }
        if (Sky.CloudCoverage <= 0.0F)
        {
            bReady = true;
            return true;
        }

        CloudMapSet Maps;
        if (!LoadCloudMaps(
                Sky.CloudShape.c_str(),
                Sky.CloudPattern.c_str(),
                Sky.CloudProfile.c_str(),
                Maps,
                ErrorMessage))
        {
            return false;
        }

        CloudGpuBinding Uploaded{};
        if (!UploadImage(Device, Maps.Shape, Shape, Uploaded.Maps[0], ErrorMessage) ||
            !UploadImage(Device, Maps.Pattern, Pattern, Uploaded.Maps[1], ErrorMessage) ||
            !UploadImage(Device, Maps.Profile, Profile, Uploaded.Maps[2], ErrorMessage))
        {
            Reset();
            return false;
        }

        Sampler = Device.CreateClampSampler(ErrorMessage);
        if (Sampler == nullptr)
        {
            Reset();
            return false;
        }

        Uploaded.Maps[3] = Sampler->GetDescriptorIndex();
        Uploaded.Volume[0] = Maps.Volume.Columns;
        Uploaded.Volume[1] = Maps.Volume.Rows;
        Uploaded.Volume[2] = Maps.Volume.Depth;
        Uploaded.Volume[3] = Maps.Volume.SliceWidth;
        Uploaded.Atlas[0] = static_cast<float>(Maps.Shape.Width);
        Uploaded.Atlas[1] = static_cast<float>(Maps.Shape.Height);
        Uploaded.Atlas[2] = static_cast<float>(Maps.Volume.Pad);
        Uploaded.Atlas[3] = static_cast<float>(Maps.Volume.SliceHeight);
        Binding = Uploaded;
        bReady = true;
        return true;
    }

    void CloudField::Reset()
    {
        Binding = {};
        Shape.reset();
        Pattern.reset();
        Profile.reset();
        Sampler.reset();
        bReady = false;
    }
}
