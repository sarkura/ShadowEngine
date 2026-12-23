#include "ThirdPartyAdapter/Mathematics/Public/GLMAdapter.h"
#include "Framework/Render/Public/CloudBinding.h"
#include "Framework/Render/Public/SkyBackground.h"

#include "Framework/Common/Public/Log.h"
#include "Framework/RHI/Public/RHIBuffer.h"
#include "Framework/RHI/Public/RHICommandList.h"
#include "Framework/RHI/Public/RHIPipeline.h"
#include "Framework/RHI/Public/RHISwapChain.h"
#include "Framework/RHI/Public/RHITexture.h"


#include <cmath>
#include <cstdint>
#include <cstring>

namespace ShadowEngine
{
    namespace
    {
        constexpr uint32 AtmosphereSunCapacity = 8;

        struct GpuSkyConstants
        {
            float InverseViewProjection[16];
            float CameraPosition[4];
            float Viewport[4];
            uint32 Environment;
            uint32 Sampler;
            uint32 Procedural;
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
            float Fog[4];
            float FogColor[4];
        };
    }

    void ApplyProjectionJitter(Mat4& Projection, float JitterX, float JitterY, float Width, float Height)
    {
        if (Width <= 0.0F || Height <= 0.0F)
        {
            return;
        }

        Projection[2][0] += (2.0F * JitterX) / Width;
        Projection[2][1] += (2.0F * JitterY) / Height;
    }

        void WriteSkyConstants(
            GpuSkyConstants& Constants,
            const RenderPassContext& Context,
            float Width,
            float Height,
            uint32 ProceduralMode,
            uint32 EnvironmentDescriptor)
        {
            const float FullWidth = static_cast<float>(Context.SwapChain->GetWidth());
            const float FullHeight = static_cast<float>(Context.SwapChain->GetHeight());
            const float Aspect = FullHeight > 0.0F ? FullWidth / FullHeight : 1.0F;
            const Mat4 View = Context.View->ViewMatrix();
            Mat4 Projection = Camera::Projection(Aspect);
            ApplyProjectionJitter(Projection, Context.ProjectionJitterX, Context.ProjectionJitterY, FullWidth, FullHeight);
            const Mat4 InverseViewProjection = GLMAdapter::Inverse(Projection * View);
            const Vec3 CameraPosition = Context.View->GetPosition();
            std::memcpy(Constants.InverseViewProjection, GLMAdapter::ValuePtr(InverseViewProjection), sizeof(Constants.InverseViewProjection));
            Constants.CameraPosition[0] = CameraPosition.x;
            Constants.CameraPosition[1] = CameraPosition.y;
            Constants.CameraPosition[2] = CameraPosition.z;
            Constants.Viewport[0] = Width;
            Constants.Viewport[1] = Height;
            Constants.Viewport[2] = Height > 0.0F ? 1.5F * GLMAdapter::Radians(Camera::VerticalFieldOfView) / Height : 0.0F;
            Constants.Environment = EnvironmentDescriptor;
            Constants.Sampler = Context.EnvironmentSampler;
            Constants.Procedural = ProceduralMode;
            const GlobalTextureSetting::Setting& Sky = Context.Sky;
            if (ProceduralMode == 0)
            {
                return;
            }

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
            Constants.Clouds = Context.CloudBinding;
            Constants.CloudTune[0] = Sky.CloudShapeScale;
            Constants.CloudTune[1] = Sky.CloudPatternScale;
            Constants.CloudTune[2] = Sky.CloudThreshold;
            Constants.CloudTune[3] = Sky.CloudOffset;
            Constants.Fog[0] = Sky.FogDensity;
            Constants.Fog[1] = Sky.FogHeight;
            Constants.Fog[2] = Sky.FogMaxOpacity;
            if (Sky.FogColor.size() >= 3)
            {
                Constants.FogColor[0] = Sky.FogColor[0];
                Constants.FogColor[1] = Sky.FogColor[1];
                Constants.FogColor[2] = Sky.FogColor[2];
            }
            if (Context.DirectLights == nullptr)
            {
                return;
            }

            for (const DirectLightRenderProxy& Light : *Context.DirectLights)
            {
                if (!Light.bAtmosphere || Light.Intensity <= 0.0F || Constants.SunCount >= AtmosphereSunCapacity)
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

                const uint32 Slot = Constants.SunCount;
                Constants.SunDirection[Slot][0] = -Light.Direction[0] / Length;
                Constants.SunDirection[Slot][1] = -Light.Direction[1] / Length;
                Constants.SunDirection[Slot][2] = -Light.Direction[2] / Length;
                Constants.SunRadiance[Slot][0] = Light.Color[0] * Light.Intensity;
                Constants.SunRadiance[Slot][1] = Light.Color[1] * Light.Intensity;
                Constants.SunRadiance[Slot][2] = Light.Color[2] * Light.Intensity;
                ++Constants.SunCount;
            }
        }

    bool TraceSkyBackground(const RenderPassContext& Context)
    {
        if (Context.Sky.Source != GlobalTextureSetting::SkySource::Procedural)
        {
            return true;
        }

        if (Context.CommandList == nullptr || Context.SkyPipeline == nullptr || Context.SkyConstants == nullptr ||
            Context.SwapChain == nullptr || Context.View == nullptr || Context.SkyTrace == nullptr)
        {
            return false;
        }

        const float Width = static_cast<float>(Context.SkyTrace->GetWidth());
        const float Height = static_cast<float>(Context.SkyTrace->GetHeight());
        GpuSkyConstants Constants{};
        WriteSkyConstants(Constants, Context, Width, Height, 1, Context.EnvironmentDescriptor);
        if (!Context.SkyConstants->Update(0, {reinterpret_cast<const uint8*>(&Constants), sizeof(Constants)}))
        {
            Log::Error("Failed to write sky constants");
            return false;
        }

        Context.CommandList->BeginRenderPass(*Context.SkyTrace, nullptr, {}, true, false);
        Context.CommandList->SetViewport({0.0F, 0.0F, Width, Height, 0.0F, 1.0F});
        Context.CommandList->SetScissor({0, 0, static_cast<int32>(Width), static_cast<int32>(Height)});
        Context.CommandList->SetPipeline(*Context.SkyPipeline);
        Context.CommandList->BindShaderResources();
        Context.CommandList->SetConstantBuffer(*Context.SkyConstants, 0);
        Context.CommandList->Draw(3);
        Context.CommandList->EndRenderPass();
        Context.CommandList->UseAsShaderResource(*Context.SkyTrace);
        return true;
    }

    bool DrawSkyBackground(const RenderPassContext& Context)
    {
        static_assert(sizeof(GpuSkyConstants) == 544);
        static_assert(sizeof(GpuSkyConstants) <= 768);
        if (!Context.InterfaceState.Light.bSkyBackground)
        {
            return true;
        }

        if (Context.CommandList == nullptr || Context.SkyPipeline == nullptr || Context.SkyConstants == nullptr ||
            Context.SwapChain == nullptr || Context.View == nullptr)
        {
            return false;
        }

        const bool bProcedural = Context.Sky.Source == GlobalTextureSetting::SkySource::Procedural;
        if (bProcedural && Context.SkyTrace == nullptr)
        {
            return false;
        }

        const float Width = static_cast<float>(Context.SwapChain->GetWidth());
        const float Height = static_cast<float>(Context.SwapChain->GetHeight());
        GpuSkyConstants Constants{};
        const uint32 Environment = bProcedural ? Context.SkyTraceDescriptor : Context.EnvironmentDescriptor;
        WriteSkyConstants(Constants, Context, Width, Height, bProcedural ? 2u : 0u, Environment);
        const uint32 Offset = bProcedural ? 768u : 0u;
        if (!Context.SkyConstants->Update(Offset, {reinterpret_cast<const uint8*>(&Constants), sizeof(Constants)}))
        {
            Log::Error("Failed to write sky constants");
            return false;
        }

        Context.CommandList->SetPipeline(*Context.SkyPipeline);
        Context.CommandList->BindShaderResources();
        Context.CommandList->SetConstantBuffer(*Context.SkyConstants, Offset);
        Context.CommandList->Draw(3);
        return true;
    }
}
