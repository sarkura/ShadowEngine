#include "Framework/Render/Public/CloudBinding.h"
#include "Framework/Render/Public/EnvironmentCube.h"

#include "Framework/Common/Public/Log.h"
#include "Framework/RHI/Public/RHIBuffer.h"
#include "Framework/RHI/Public/RHICommandList.h"
#include "Framework/RHI/Public/RHIDefinitions.h"
#include "Framework/RHI/Public/RHIDevice.h"
#include "Framework/RHI/Public/RHIPipeline.h"
#include "Framework/RHI/Public/RHIPipelineLayout.h"
#include "Framework/RHI/Public/RHITexture.h"
#include "Framework/Shader/Public/ShaderManager.h"

#include <cmath>
#include <cstring>
#include <format>
#include <span>
#include <string>

namespace ShadowEngine
{
    namespace
    {
        constexpr uint32 AtmosphereSunCapacity = 8;

        struct AtmosphereGpuConstants
        {
            float FaceSize[2];
            uint32 Output;
            uint32 SunCount;
            float RayleighHeight[4];
            float MieTerms[4];
            float Planet[4];
            uint32 ViewSteps;
            uint32 LightSteps;
            uint32 Pad[2];
            float Cloud[4];
            CloudGpuBinding Clouds;
            float CloudTune[4];
            float SunDirection[AtmosphereSunCapacity][4];
            float SunRadiance[AtmosphereSunCapacity][4];
        };
    }

    bool EnvironmentCube::Ensure(
        RHIDevice& Device,
        ShaderManager& Shaders,
        RHICommandList& Commands,
        uint32 EquirectDescriptor,
        uint32 EquirectSampler,
        uint32 FaceSize,
        std::string* ErrorMessage)
    {
        static_assert(sizeof(GpuConstants) == 32);
        if (bReady)
        {
            return true;
        }

        if (FaceSize == 0)
        {
            SetErrorMessage(ErrorMessage, "Environment cube face size is zero");
            return false;
        }

        if (Pipeline == nullptr)
        {
            const ShaderHandle Shader = Shaders.Register("PostProcess/Fullscreen.slang", "Sky/EquirectToCube.slang", {}, {});
            if (!Shader.IsValid() || !Shaders.LoadShaders(Device, Shader, ErrorMessage))
            {
                return false;
            }

            const ShaderReflection* VertexReflection = Shaders.GetReflection(Shader, ERHIShaderStage::Vertex);
            const ShaderReflection* PixelReflection = Shaders.GetReflection(Shader, ERHIShaderStage::Pixel);
            const RHIPipelineLayout Layout = VertexReflection != nullptr && PixelReflection != nullptr
                ? RHIPipelineLayout::FromReflection(*VertexReflection, *PixelReflection)
                : RHIPipelineLayout{};
            RHIGraphicsPipelineDesc PipelineDesc;
            PipelineDesc.VertexShader = Shaders.GetVertexShader(Shader);
            PipelineDesc.PixelShader = Shaders.GetPixelShader(Shader);
            PipelineDesc.Layout = &Layout;
            PipelineDesc.RenderTargetFormats[0] = ERHIFormat::R32G32B32A32_Float;
            PipelineDesc.Topology = ERHIPrimitiveTopology::TriangleList;
            PipelineDesc.bEnableDepth = false;
            Pipeline = Device.CreateGraphicsPipeline(PipelineDesc, ErrorMessage);
            ConstantBuffer = Device.CreateConstantBuffer(256 * 6, ErrorMessage);
            if (Pipeline == nullptr || ConstantBuffer == nullptr)
            {
                return false;
            }
        }

        Texture = Device.CreateCubeTarget(FaceSize, ErrorMessage);
        if (Texture == nullptr || !Device.CreateShaderResourceView(*Texture, Descriptor, ErrorMessage))
        {
            return false;
        }

        Commands.Begin();
        for (uint32 Face = 0; Face < 6; ++Face)
        {
            GpuConstants Constants{};
            Constants.DestSize[0] = static_cast<float>(FaceSize);
            Constants.DestSize[1] = static_cast<float>(FaceSize);
            Constants.Face = Face;
            Constants.Source = EquirectDescriptor;
            Constants.Sampler = EquirectSampler;
            const std::span<const uint8> Bytes(reinterpret_cast<const uint8*>(&Constants), sizeof(Constants));
            if (!ConstantBuffer->Update(Face * 256, Bytes))
            {
                Commands.End();
                SetErrorMessage(ErrorMessage, "Failed to write environment cube constants");
                return false;
            }

            Commands.BeginRenderPass(*Texture, nullptr, {}, false, false, Face);
            Commands.SetViewport({0.0F, 0.0F, static_cast<float>(FaceSize), static_cast<float>(FaceSize), 0.0F, 1.0F});
            Commands.SetScissor({0, 0, static_cast<int32>(FaceSize), static_cast<int32>(FaceSize)});
            Commands.SetPipeline(*Pipeline);
            Commands.BindShaderResources();
            Commands.SetConstantBuffer(*ConstantBuffer, Face * 256);
            Commands.Draw(3);
            Commands.EndRenderPass();
        }
        Commands.UseAsShaderResource(*Texture);
        Commands.End();
        Device.SubmitCommandList(Commands);
        Device.WaitIdle();
        bReady = true;
        return true;
    }

    bool EnvironmentCube::EnsureProcedural(
        RHIDevice& Device,
        ShaderManager& Shaders,
        RHICommandList& Commands,
        const GlobalTextureSetting::Setting& Sky,
        const std::vector<DirectLightRenderProxy>& Lights,
        const CloudGpuBinding& Clouds,
        std::string* ErrorMessage)
    {
        static_assert(sizeof(AtmosphereGpuConstants) == 416);
        if (bReady)
        {
            return true;
        }

        const uint32 FaceSize = static_cast<uint32>(Sky.FaceSize);
        if (Pipeline == nullptr)
        {
            RHIShader* ComputeShader = Shaders.LoadStandalone(
                Device,
                "Sky/ProceduralSky.slang",
                "ComputeMain",
                ERHIShaderStage::Compute,
                ErrorMessage);
            if (ComputeShader == nullptr)
            {
                return false;
            }

            Pipeline = Device.CreateComputePipeline(*ComputeShader, ErrorMessage);
            ConstantBuffer = Device.CreateConstantBuffer(512, ErrorMessage);
            if (Pipeline == nullptr || ConstantBuffer == nullptr)
            {
                return false;
            }
        }

        Texture = Device.CreateCubeTarget(FaceSize, ErrorMessage, true);
        if (Texture == nullptr ||
            !Device.CreateShaderResourceView(*Texture, Descriptor, ErrorMessage) ||
            !Device.CreateUnorderedAccessView(*Texture, UnorderedAccess, ErrorMessage))
        {
            return false;
        }

        AtmosphereGpuConstants Constants{};
        Constants.FaceSize[0] = static_cast<float>(FaceSize);
        Constants.FaceSize[1] = static_cast<float>(FaceSize);
        Constants.Output = UnorderedAccess;
        Constants.RayleighHeight[0] = Sky.Rayleigh[0];
        Constants.RayleighHeight[1] = Sky.Rayleigh[1];
        Constants.RayleighHeight[2] = Sky.Rayleigh[2];
        Constants.RayleighHeight[3] = Sky.RayleighHeight;
        Constants.MieTerms[0] = Sky.Mie;
        Constants.MieTerms[1] = Sky.MieAbsorption;
        Constants.MieTerms[2] = Sky.MieHeight;
        Constants.MieTerms[3] = Sky.MieG;
        Constants.Planet[0] = Sky.PlanetRadius;
        Constants.Planet[1] = Sky.AtmosphereRadius;
        Constants.Planet[2] = Sky.ViewerHeight;
        Constants.Planet[3] = Sky.SunRadius;
        Constants.ViewSteps = static_cast<uint32>(Sky.ViewSteps);
        Constants.LightSteps = static_cast<uint32>(Sky.LightSteps);
        Constants.Cloud[0] = Sky.CloudCoverage;
        Constants.Cloud[1] = Sky.CloudAltitude;
        Constants.Cloud[2] = Sky.CloudThickness;
        Constants.Cloud[3] = Sky.CloudDensity;
        Constants.Clouds = Clouds;
        Constants.CloudTune[0] = Sky.CloudShapeScale;
        Constants.CloudTune[1] = Sky.CloudPatternScale;
        Constants.CloudTune[2] = Sky.CloudThreshold;
        Constants.CloudTune[3] = Sky.CloudOffset;

        std::string Dropped;
        for (const DirectLightRenderProxy& Light : Lights)
        {
            if (!Light.bAtmosphere || Light.Intensity <= 0.0F)
            {
                continue;
            }

            const float Length = std::sqrt(
                Light.Direction[0] * Light.Direction[0] +
                Light.Direction[1] * Light.Direction[1] +
                Light.Direction[2] * Light.Direction[2]);
            if (Length <= 0.0F)
            {
                continue;
            }

            if (Constants.SunCount >= AtmosphereSunCapacity)
            {
                if (!Dropped.empty())
                {
                    Dropped += ", ";
                }
                Dropped += std::to_string(Light.Index);
                continue;
            }

            const uint32 Slot = Constants.SunCount;
            Constants.SunDirection[Slot][0] = -Light.Direction[0] / Length;
            Constants.SunDirection[Slot][1] = -Light.Direction[1] / Length;
            Constants.SunDirection[Slot][2] = -Light.Direction[2] / Length;
            Constants.SunRadiance[Slot][0] = Light.Color[0] * Light.Intensity;
            Constants.SunRadiance[Slot][1] = Light.Color[1] * Light.Intensity;
            Constants.SunRadiance[Slot][2] = Light.Color[2] * Light.Intensity;
            ++Constants.SunCount;
        }

        if (!Dropped.empty())
        {
            Log::Warning(
                "Atmosphere sky keeps the first {} directional lights. Dropped {}",
                AtmosphereSunCapacity,
                Dropped);
        }

        const std::span<const uint8> Bytes(reinterpret_cast<const uint8*>(&Constants), sizeof(Constants));
        if (!ConstantBuffer->Update(0, Bytes))
        {
            SetErrorMessage(ErrorMessage, "Failed to write procedural sky constants");
            return false;
        }

        Commands.Begin();
        Commands.UseAsUnorderedAccess(*Texture);
        Commands.SetPipeline(*Pipeline);
        Commands.BindShaderResources();
        Commands.SetConstantBuffer(*ConstantBuffer, 0);
        Commands.Dispatch((FaceSize + 7u) / 8u, (FaceSize + 7u) / 8u, 6);
        Commands.UseAsShaderResource(*Texture);
        Commands.End();
        Device.SubmitCommandList(Commands);
        Device.WaitIdle();
        bReady = true;
        Log::Info(
            "Procedural sky built ({} per face) from {} atmosphere light(s)",
            FaceSize,
            Constants.SunCount);
        return true;
    }
}
