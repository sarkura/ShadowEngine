#include "Framework/Render/Public/ForwardRenderer.h"

#include "Framework/Asset/Public/AssetManager.h"
#include "Framework/Asset/Public/TextureAsset.h"
#include "Framework/Common/Public/Log.h"
#include "Framework/Config/Public/ConfigManager.h"
#include "Framework/UI/Public/UIManager.h"
#include "Framework/RHI/Public/RHIDefinitions.h"
#include "Framework/RHI/Public/RHIDevice.h"
#include "Framework/RHI/Public/RHIPipelineLayout.h"
#include "Framework/RHI/Public/RHISwapChain.h"
#include "Framework/Shader/Public/ShaderManager.h"

#include <cstring>

namespace ShadowEngine
{
    namespace
    {
        constexpr uint32 ForwardPointLightLimit = 4;
        constexpr uint32 ForwardAreaLightLimit = 2;

        float Halton(uint32 Index, uint32 Base)
        {
            float Result = 0.0F;
            float Fraction = 1.0F;
            while (Index > 0)
            {
                Fraction /= static_cast<float>(Base);
                Result += Fraction * static_cast<float>(Index % Base);
                Index /= Base;
            }
            return Result;
        }
    }

    ForwardRenderer::ForwardRenderer()
    {
        FramePass = &Pass;
        Shadows = CreateShadowTechnique();
    }

    bool ForwardRenderer::PrepareFrame()
    {
        std::string Error;
        if (DepthPrepassPipeline == nullptr)
        {
            const ShaderHandle DepthShader = ShaderLibrary->Register(
                "Depth/DepthPrepass.slang",
                "Depth/DepthPrepass.slang",
                {},
                {});
            if (!DepthShader.IsValid() || !ShaderLibrary->LoadShaders(*Device, DepthShader, &Error))
            {
                Log::Error("{}", Error);
                return false;
            }

            const ShaderReflection* VertexReflection = ShaderLibrary->GetReflection(DepthShader, ERHIShaderStage::Vertex);
            const ShaderReflection* PixelReflection = ShaderLibrary->GetReflection(DepthShader, ERHIShaderStage::Pixel);
            const RHIPipelineLayout Layout = VertexReflection != nullptr && PixelReflection != nullptr
                ? RHIPipelineLayout::FromReflection(*VertexReflection, *PixelReflection)
                : RHIPipelineLayout{};
            constexpr RHIInputElement InputLayout[] = {
                {"POSITION", 0, 0, ERHIVertexFormat::Float32x3},
            };
            RHIShader* MeshShader = ShaderLibrary->LoadStandalone(
                *Device,
                "Mesh/PositionMesh.slang",
                "MeshMain",
                ERHIShaderStage::Mesh,
                &Error);
            if (MeshShader == nullptr)
            {
                Log::Error("{}", Error);
                return false;
            }

            RHIGraphicsPipelineDesc PipelineDesc;
            PipelineDesc.MeshShader = MeshShader;
            PipelineDesc.PixelShader = ShaderLibrary->GetPixelShader(DepthShader);
            PipelineDesc.Layout = &Layout;
            PipelineDesc.RenderTargetFormats[0] = ERHIFormat::R16G16B16A16_Float;
            PipelineDesc.Topology = ERHIPrimitiveTopology::TriangleList;
            PipelineDesc.InputLayout = InputLayout;
            PipelineDesc.bEnableDepth = true;
            PipelineDesc.bWriteDepth = true;
            PipelineDesc.bDepthEqual = false;
            PipelineDesc.bWriteColor = false;
            PipelineDesc.DepthFormat = ERHIFormat::D32_Float;
            PipelineDesc.bFrontCounterClockwise = true;
            PipelineDesc.Cull = ERHICullMode::Back;
            DepthPrepassPipeline = Device->CreateGraphicsPipeline(PipelineDesc, &Error);
            PipelineDesc.Cull = ERHICullMode::None;
            DepthPrepassTwoSidedPipeline = Device->CreateGraphicsPipeline(PipelineDesc, &Error);
            if (DepthPrepassPipeline == nullptr || DepthPrepassTwoSidedPipeline == nullptr)
            {
                Log::Error("{}", Error);
                return false;
            }
        }

        if (!EnvironmentCubeMap.IsReady())
        {
            const GlobalTextureSetting::Setting Sky = ConfigManager::Get().GetGlobalTextureSetting();
            if (Sky.Source == GlobalTextureSetting::SkySource::Hdr)
            {
                const TextureAsset* Environment = Assets->ResolveTexture(Assets->GetEnvironmentMap());
                const uint32 SourceWidth = Environment != nullptr && !Environment->GetMips().empty()
                    ? Environment->GetMips().front().Width
                    : 0;
                const uint32 FaceSize = SourceWidth / 4;
                if (!EnvironmentCubeMap.Ensure(
                        *Device,
                        *ShaderLibrary,
                        *CommandList,
                        EnvironmentDescriptor,
                        EnvironmentSampler,
                        FaceSize,
                        &Error))
                {
                    Log::Error("{}", Error);
                    return false;
                }

                EnvironmentDescriptor = EnvironmentCubeMap.GetDescriptor();
                ReleaseUploadedTexture(Assets->GetEnvironmentMap());
                Log::Info("Environment cube built ({} per face) and the equirectangular source was released", FaceSize);
            }
            else if (!EnvironmentCubeMap.EnsureProcedural(
                    *Device,
                    *ShaderLibrary,
                    *CommandList,
                    Sky,
                    SceneProxy.DirectLights,
                    Clouds.GetBinding(),
                    &Error))
            {
                Log::Error("{}", Error);
                return false;
            }
            else
            {
                EnvironmentDescriptor = EnvironmentCubeMap.GetDescriptor();
            }
        }

        if (!Lighting.Ensure(*Device, *ShaderLibrary, *CommandList, EnvironmentDescriptor, EnvironmentSampler, &Error))
        {
            Log::Error("{}", Error);
            return false;
        }

        if (!Post.Ensure(*Device, *ShaderLibrary, *DepthBuffer, SwapChain->GetWidth(), SwapChain->GetHeight(), SwapChain->GetFormat(), &Error))
        {
            Log::Error("{}", Error);
            return false;
        }

        if (Shadows == nullptr || !Shadows->Ensure(*Device, *ShaderLibrary, &Error))
        {
            Log::Error("{}", Error);
            return false;
        }

        if (UIManager::Get().GetState().Post.bTAA)
        {
            ProjectionJitterX = Halton(FrameIndex, 2) - 0.5F;
            ProjectionJitterY = Halton(FrameIndex, 3) - 0.5F;
            ++FrameIndex;
            if (FrameIndex == 0)
            {
                FrameIndex = 1;
            }
        }
        else
        {
            ProjectionJitterX = 0.0F;
            ProjectionJitterY = 0.0F;
        }

        SelectVisiblePointLights(ForwardPointLightLimit, VisiblePointLights);
        SelectVisibleAreaLights(ForwardAreaLightLimit, VisibleAreaLights);
        if (!Shadows->Prepare(
                MeshBatches,
                SceneProxy.Meshes,
                *Assets,
                ViewCamera,
                SceneProxy.DirectLights,
                VisiblePointLights,
                VisibleAreaLights,
                &Error))
        {
            Log::Error("{}", Error);
            return false;
        }

        DirectLightGpu = Shadows->GetDirectLights();
        bDirectLightGpuReady = true;
        return true;
    }

    void ForwardRenderer::PopulateContext(RenderPassContext& Context)
    {
        Renderer::PopulateContext(Context);
        Context.PointLights = &VisiblePointLights;
        Context.AreaLights = &VisibleAreaLights;
        Context.SkyLight = SceneProxy.bHasSkyLight ? &SceneProxy.SkyLight : nullptr;
        Context.Shadow = &Shadows->GetBinding();
        Context.Shadows = Shadows.get();
        Context.ShadowCasters = &SceneProxy.Meshes;
        Context.SkyPipeline = SkyPipeline.get();
        Context.DepthPrepassPipeline = DepthPrepassPipeline.get();
        Context.DepthPrepassTwoSidedPipeline = DepthPrepassTwoSidedPipeline.get();
        Context.SkyConstants = SkyConstantBuffer.get();
        Context.ImageBasedLight = &Lighting.GetBinding();
        Context.EnvironmentDescriptor = EnvironmentDescriptor;
        Context.EnvironmentSampler = EnvironmentSampler;
        Context.CloudBinding = Clouds.GetBinding();
        Context.SceneColor = Post.GetSceneColor();
        Context.Post = &Post;
        Context.ProjectionJitterX = ProjectionJitterX;
        Context.ProjectionJitterY = ProjectionJitterY;
        Context.PreviousViewProjection = bHasPrevious ? PreviousViewProjection : nullptr;
        Context.PreviousWorlds = bHasPrevious ? &PreviousWorlds : nullptr;
        Context.StoredViewProjection = PreviousViewProjection;
    }

    void ForwardRenderer::StoreFrameHistory()
    {
        PreviousWorlds.resize(SceneProxy.Meshes.size() * 16);
        for (size_t Index = 0; Index < SceneProxy.Meshes.size(); ++Index)
        {
            std::memcpy(PreviousWorlds.data() + Index * 16, SceneProxy.Meshes[Index].World, sizeof(float) * 16);
        }
        bHasPrevious = true;
    }

    const char* ForwardRenderer::GetName() const
    {
        return "ForwardRenderer";
    }
}
