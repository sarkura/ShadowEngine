#include "ThirdPartyAdapter/Mathematics/Public/GLMAdapter.h"
#include "Framework/Render/Public/ForwardRenderPass.h"

#include "Framework/Render/Public/InstanceScene.h"
#include "Framework/Render/Public/ImageBasedLighting.h"
#include "Framework/Render/Public/PostProcess.h"
#include "Framework/Render/Public/RenderGraph.h"
#include "Framework/Render/Public/UIRender.h"
#include "Framework/Render/Public/SkyBackground.h"

#include "Framework/Asset/Public/AssetManager.h"
#include "Framework/Asset/Public/MeshAsset.h"
#include "Framework/Common/Public/Log.h"
#include "Framework/Material/Public/Material.h"
#include "Framework/Material/Public/MaterialInstance.h"
#include "Framework/Material/Public/MaterialParameter.h"
#include "Framework/RHI/Public/RHIBuffer.h"
#include "Framework/RHI/Public/RHICommandList.h"
#include "Framework/RHI/Public/RHIDevice.h"
#include "Framework/RHI/Public/RHISwapChain.h"
#include "Framework/RHI/Public/RHIPipelineLayout.h"
#include "Framework/RHI/Public/RHITexture.h"
#include "Framework/Shader/Public/ShaderManager.h"


#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <map>
#include <string>
#include <vector>

namespace ShadowEngine
{
    namespace
    {
        uint32 PointLightCapacity(const RHIPipelineLayout& Layout)
        {
            uint32 Capacity = 0;
            for (const RHIPipelineLayout::Uniform& Uniform : Layout.Uniforms)
            {
                if (Uniform.Name.rfind("ForwardPointLight[", 0) == 0 && Uniform.Name.ends_with(".Position"))
                {
                    ++Capacity;
                }
            }
            return Capacity;
        }

        bool WriteImageBasedLight(uint8* Destination, const RHIPipelineLayout& Layout, const ImageBasedLightBinding& Binding)
        {
            const auto Write = [&](const char* Name, uint32 Index) -> bool
            {
                if (Layout.WriteDescriptorIndex(Destination, Name, Index))
                {
                    return true;
                }

                Log::Error("Image based light binding {} is missing from the constant layout", Name);
                return false;
            };

            return Write("Irradiance", Binding.Irradiance) &&
                Write("Prefiltered0", Binding.Prefiltered0) &&
                Write("Prefiltered1", Binding.Prefiltered1) &&
                Write("Prefiltered2", Binding.Prefiltered2) &&
                Write("Prefiltered3", Binding.Prefiltered3) &&
                Write("BrdfLut", Binding.BrdfLut) &&
                Write("EnvironmentSampler", Binding.EnvironmentSampler) &&
                Write("BrdfSampler", Binding.BrdfSampler);
        }

        bool WriteShadowUniform(uint8* Destination, const RHIPipelineLayout& Layout, const char* Name, const float Value[4])
        {
            for (const RHIPipelineLayout::Uniform& Uniform : Layout.Uniforms)
            {
                if (Uniform.Name == Name)
                {
                    Layout.WriteUniform(Destination, Name, Value);
                    return true;
                }
            }

            Log::Error("Shadow binding {} is missing from the constant layout", Name);
            return false;
        }

        bool WriteShadow(
            uint8* Destination,
            const RHIPipelineLayout& Layout,
            const ForwardShadowBinding& Binding,
            uint32 DirectLightBuffer)
        {
            const float Settings[4] = {Binding.Settings[0], Binding.Settings[1], Binding.Settings[2], Binding.Settings[3]};
            if (!WriteShadowUniform(Destination, Layout, "ForwardShadow.Settings", Settings) ||
                !WriteShadowUniform(Destination, Layout, "ForwardShadow.VirtualInfo", Binding.VirtualInfo))
            {
                return false;
            }

            for (const RHIPipelineLayout::ConstantBuffer& Buffer : Layout.ConstantBuffers)
            {
                if (Buffer.Size > 1024)
                {
                    Log::Error("Material constants exceed the 1024-byte slot");
                    return false;
                }
            }

            const auto Write = [&](const char* Name, uint32 Index) -> bool
            {
                if (Layout.WriteDescriptorIndex(Destination, Name, Index))
                {
                    return true;
                }

                Log::Error("Shadow binding {} is missing from the constant layout", Name);
                return false;
            };

            return Write("DirectMap", Binding.DirectMap) &&
                Write("PageTable", Binding.PageTable) &&
                Write("PageSampler", Binding.PageSampler) &&
                Write("DirectLightBuffer", DirectLightBuffer);
        }

        struct GpuObjectConstants
        {
            float ViewProjection[16];
            float World[16];
            float NormalMatrix[16];
            float CameraPosition[4];
            float LightDirection[4];
            float LightColor[4];
            float PreviousViewProjection[16];
            float PreviousWorld[16];
            uint32 DirectLightBuffer;
            uint32 DirectLightCount;
            uint32 DirectPad0;
            uint32 DirectPad1;
            float UnjitteredViewProjection[16];
        };
    }

    bool ForwardRenderPass::Execute(const RenderQueue& Queue, const RenderPassContext& Context)
    {
        static_assert(sizeof(GpuObjectConstants) == 448);
        static_assert(sizeof(GpuObjectConstants) <= 1024);
        if (Context.Device == nullptr || Context.SwapChain == nullptr || Context.CommandList == nullptr ||
            Context.ConstantBuffer == nullptr || Context.DepthBuffer == nullptr || Context.Assets == nullptr ||
            Context.Shaders == nullptr || Context.View == nullptr || Context.Batches == nullptr ||
            Context.TextureDescriptors == nullptr || Context.Samplers == nullptr ||
            Context.PointLights == nullptr || Context.AreaLights == nullptr || Context.SceneColor == nullptr ||
            Context.DepthPrepassPipeline == nullptr || Context.DepthPrepassTwoSidedPipeline == nullptr ||
            Context.ImageBasedLight == nullptr || Context.Post == nullptr ||
            Context.Shadow == nullptr || Context.Shadows == nullptr || Context.ShadowCasters == nullptr ||
            Context.Instances == nullptr)
        {
            return false;
        }

        const std::vector<RenderItem>& Items = Queue.GetItems();
        if (!Context.Instances->Build(Items, *Context.Batches, *Context.Assets, Context.PreviousWorlds, nullptr))
        {
            return false;
        }
        const std::vector<InstanceGroup>& Groups = Context.Instances->GetGroups();
        if (Groups.size() > Context.ConstantCapacity)
        {
            Log::Error("Scene has more objects than the constant buffer can hold");
            return false;
        }

        const float Width = static_cast<float>(Context.SwapChain->GetWidth());
        const float Height = static_cast<float>(Context.SwapChain->GetHeight());
        const float Aspect = Height > 0.0F ? Width / Height : 1.0F;
        const Mat4 View = Context.View->ViewMatrix();
        Mat4 Projection = Camera::Projection(Aspect);
        const Mat4 UnjitteredViewProjection = Projection * View;
        ApplyProjectionJitter(Projection, Context.ProjectionJitterX, Context.ProjectionJitterY, Width, Height);
        const Mat4 ViewProjection = Projection * View;
        const Mat4 InverseViewProjection = GLMAdapter::Inverse(ViewProjection);
        const Vec3 CameraPosition = Context.View->GetPosition();
        if (Context.Post == nullptr || Context.SceneColor == nullptr)
        {
            Log::Error("Forward post process is missing");
            return false;
        }

        DirectLightRenderProxy Direct{};
        Direct.Intensity = 0.0F;
        if (Context.DirectLights != nullptr && !Context.DirectLights->empty())
        {
            Direct = Context.DirectLights->front();
        }

        SkyLightRenderProxy Sky{};
        Sky.Intensity = 0.0F;
        if (Context.SkyLight != nullptr)
        {
            Sky = *Context.SkyLight;
        }
        if (!Context.InterfaceState.Light.bImageBasedLighting)
        {
            Sky.Intensity = 0.0F;
        }

        std::vector<uint8> Constants(Groups.size() * Context.ConstantAlignment);
        for (size_t Index = 0; Index < Groups.size(); ++Index)
        {
            const RenderItem& Item = Items[Groups[Index].SourceItem];
            const MeshAsset* Mesh = Context.Assets->ResolveMesh(Item.Mesh);
            const MaterialInstance* Instance = Context.Assets->ResolveMaterialInstance(Item.Material);
            const Material* BoundMaterial = Instance == nullptr ? nullptr : Context.Assets->ResolveMaterial(Instance->GetBaseMaterial());
            const ShaderHandle* Shader = BoundMaterial == nullptr ? nullptr : BoundMaterial->FindShader("ForwardRenderer");
            if (Mesh == nullptr || Instance == nullptr || Shader == nullptr ||
                Context.Shaders->GetVertexShader(*Shader) == nullptr ||
                Context.Shaders->GetPixelShader(*Shader) == nullptr ||
                FindMeshBatch(*Context.Batches, Item.Mesh, Item.Section) == nullptr)
            {
                Log::Error("Render item is missing a mesh, material, or shader");
                return false;
            }

            const MaterialParameterBlock* Parameter = Instance->FindParameters("ForwardRenderer");
            GpuObjectConstants Slot{};
            std::memcpy(Slot.ViewProjection, GLMAdapter::ValuePtr(ViewProjection), sizeof(Slot.ViewProjection));
            std::memcpy(Slot.World, Item.World, sizeof(Slot.World));
            std::memcpy(Slot.NormalMatrix, Item.NormalMatrix, sizeof(Slot.NormalMatrix));
            Slot.CameraPosition[0] = CameraPosition.x;
            Slot.CameraPosition[1] = CameraPosition.y;
            Slot.CameraPosition[2] = CameraPosition.z;
            Slot.LightDirection[0] = Direct.Direction[0];
            Slot.LightDirection[1] = Direct.Direction[1];
            Slot.LightDirection[2] = Direct.Direction[2];
            Slot.LightColor[0] = Direct.Color[0];
            Slot.LightColor[1] = Direct.Color[1];
            Slot.LightColor[2] = Direct.Color[2];
            Slot.LightColor[3] = Direct.Intensity;
            if (Context.PreviousViewProjection != nullptr)
            {
                std::memcpy(Slot.PreviousViewProjection, Context.PreviousViewProjection, sizeof(Slot.PreviousViewProjection));
            }
            else
            {
                std::memcpy(Slot.PreviousViewProjection, GLMAdapter::ValuePtr(UnjitteredViewProjection), sizeof(Slot.PreviousViewProjection));
            }
            std::memcpy(Slot.UnjitteredViewProjection, GLMAdapter::ValuePtr(UnjitteredViewProjection), sizeof(Slot.UnjitteredViewProjection));
            const size_t PreviousIndex = static_cast<size_t>(Item.ProxyIndex) * 16;
            if (Context.PreviousWorlds != nullptr && PreviousIndex + 16 <= Context.PreviousWorlds->size())
            {
                std::memcpy(Slot.PreviousWorld, Context.PreviousWorlds->data() + PreviousIndex, sizeof(Slot.PreviousWorld));
            }
            else
            {
                std::memcpy(Slot.PreviousWorld, Slot.World, sizeof(Slot.PreviousWorld));
            }
            Slot.DirectLightBuffer = Context.DirectLightBuffer;
            Slot.DirectLightCount = Context.DirectLightCount;
            const float SkyColor[4] = {Sky.Color[0], Sky.Color[1], Sky.Color[2], Sky.Intensity};
            MaterialParameter::TextureBinding Textures;
            std::map<std::string, std::array<float, 4>> ScalarValues;
            if (Parameter != nullptr)
            {
                Textures = MaterialParameter::GetTextureBinding(*Parameter);
                for (const auto& [Name, Scalar] : Parameter->Scalars)
                {
                    ScalarValues.emplace(Name, Scalar.Value);
                }
            }
            const auto ResolveTexture = [&](TextureAssetHandle Handle, uint32& Index) -> bool
            {
                if (!Handle.IsValid())
                {
                    return true;
                }

                const auto Found = Context.TextureDescriptors->find(Handle.Index);
                if (Found == Context.TextureDescriptors->end())
                {
                    Log::Error("Material descriptor is missing");
                    return false;
                }

                Index = Found->second;
                return true;
            };
            uint32 SamplerDescriptor = InvalidShaderDescriptor;
            std::map<std::string, uint32> TextureIndices;
            for (const auto& [Name, Handle] : Textures.Textures)
            {
                uint32 Index = InvalidShaderDescriptor;
                if (!ResolveTexture(Handle, Index))
                {
                    return false;
                }

                TextureIndices.emplace(Name, Index);
            }
            if (Textures.Sampler.IsValid())
            {
                const auto Sampler = Context.Samplers->find(Textures.Sampler.Index);
                if (Sampler == Context.Samplers->end() || Sampler->second == nullptr)
                {
                    Log::Error("Material descriptor is missing");
                    return false;
                }

                SamplerDescriptor = Sampler->second->GetDescriptorIndex();
            }

            uint8* Destination = Constants.data() + Index * Context.ConstantAlignment;
            std::memcpy(Destination, &Slot, sizeof(Slot));
            const MeshBatch* Batch = Groups[Index].Batch;
            if (Batch != nullptr)
            {
                Batch->Layout.WriteScalars(Destination, ScalarValues);
                const uint32 PointCapacity = PointLightCapacity(Batch->Layout);
                if (PointCapacity == 0 && !Context.PointLights->empty())
                {
                    Log::Error("Forward point light uniforms are missing");
                    return false;
                }
                static size_t LoggedPointLightCount = 0;
                if (Context.PointLights->size() > PointCapacity && LoggedPointLightCount != Context.PointLights->size())
                {
                    Log::Warning(
                        "Forward renderer keeps the first {} point lights and ignores {}",
                        PointCapacity,
                        Context.PointLights->size() - PointCapacity);
                    LoggedPointLightCount = Context.PointLights->size();
                }
                const size_t PointCount = std::min(Context.PointLights->size(), static_cast<size_t>(PointCapacity));
                for (size_t LightIndex = 0; LightIndex < PointCount; ++LightIndex)
                {
                    const PointLightRenderProxy& Point = (*Context.PointLights)[LightIndex];
                    const float PointPosition[4] = {Point.Position[0], Point.Position[1], Point.Position[2], Point.Radius};
                    const float PointColor[4] = {Point.Color[0], Point.Color[1], Point.Color[2], Point.Intensity};
                    const std::string Prefix = "ForwardPointLight[" + std::to_string(LightIndex) + "]";
                    Batch->Layout.WriteUniform(Destination, Prefix + ".Position", PointPosition);
                    Batch->Layout.WriteUniform(Destination, Prefix + ".Color", PointColor);
                }
                const size_t AreaCount = std::min<size_t>(Context.AreaLights->size(), 2);
                for (size_t LightIndex = 0; LightIndex < AreaCount; ++LightIndex)
                {
                    const AreaLightRenderProxy& Area = (*Context.AreaLights)[LightIndex];
                    const float AreaPosition[4] = {Area.Position[0], Area.Position[1], Area.Position[2], Area.Radius};
                    const float AreaDirection[4] = {Area.Direction[0], Area.Direction[1], Area.Direction[2], Area.Width};
                    const float AreaTangent[4] = {Area.Tangent[0], Area.Tangent[1], Area.Tangent[2], Area.Height};
                    const float AreaColor[4] = {Area.Color[0], Area.Color[1], Area.Color[2], Area.Intensity};
                    const std::string Prefix = "ForwardAreaLight[" + std::to_string(LightIndex) + "]";
                    Batch->Layout.WriteUniform(Destination, Prefix + ".Position", AreaPosition);
                    Batch->Layout.WriteUniform(Destination, Prefix + ".Direction", AreaDirection);
                    Batch->Layout.WriteUniform(Destination, Prefix + ".Tangent", AreaTangent);
                    Batch->Layout.WriteUniform(Destination, Prefix + ".Color", AreaColor);
                }
                Batch->Layout.WriteUniform(Destination, "ForwardSkyLight.Color", SkyColor);
                Batch->Layout.WriteDescriptors(Destination, TextureIndices, SamplerDescriptor);
                ForwardShadowBinding ShadowBinding = *Context.Shadow;
                if (Batch->Surface == EMaterialSurface::Translucent)
                {
                    ShadowBinding.DirectMap = InvalidShaderDescriptor;
                    ShadowBinding.PageTable = InvalidShaderDescriptor;
                }
                if (!WriteImageBasedLight(Destination, Batch->Layout, *Context.ImageBasedLight) ||
                    !WriteShadow(Destination, Batch->Layout, ShadowBinding, Context.DirectLightBuffer))
                {
                    return false;
                }
            }
        }
        if (!Constants.empty() && !Context.ConstantBuffer->Update(0, Constants))
        {
            Log::Error("Failed to write scene constants");
            return false;
        }

        const RHIRect Window{
            0,
            0,
            static_cast<int32>(Context.SwapChain->GetWidth()),
            static_cast<int32>(Context.SwapChain->GetHeight())};
        std::vector<uint32> DepthGroups;
        std::vector<uint32> TranslucentGroups;
        DepthGroups.reserve(Groups.size());
        TranslucentGroups.reserve(Groups.size());
        for (uint32 Index = 0; Index < static_cast<uint32>(Groups.size()); ++Index)
        {
            if (Groups[Index].Surface == EMaterialSurface::Translucent)
            {
                TranslucentGroups.push_back(Index);
            }
            else
            {
                DepthGroups.push_back(Index);
            }
        }
        const auto SurfaceDistance = [&](uint32 Index) -> float
        {
            const float OffsetX = Groups[Index].Origin[0] - CameraPosition.x;
            const float OffsetY = Groups[Index].Origin[1] - CameraPosition.y;
            const float OffsetZ = Groups[Index].Origin[2] - CameraPosition.z;
            return OffsetX * OffsetX + OffsetY * OffsetY + OffsetZ * OffsetZ;
        };
        std::stable_sort(TranslucentGroups.begin(), TranslucentGroups.end(), [&](uint32 Left, uint32 Right)
        {
            return SurfaceDistance(Left) > SurfaceDistance(Right);
        });
        const auto DrawShaded = [&](uint32 Index)
        {
            Context.Instances->Draw(
                *Context.CommandList,
                Index,
                *Groups[Index].Batch->Pipeline,
                *Context.ConstantBuffer,
                Index * Context.ConstantAlignment);
        };

        RenderGraph Graph;
        const RenderGraphResource SceneInputs = Graph.ImportResource("SceneInputs");
        const RenderGraphResource ShadowMaps = Graph.CreateResource("ShadowMaps");
        const RenderGraphResource MainDepth = Graph.CreateResource("MainDepth");
        const RenderGraphResource SceneColor = Graph.CreateResource("SceneColor");
        const RenderGraphResource BackBuffer = Graph.CreateResource("BackBuffer");
        const RenderGraphResource InterfaceOutput = Graph.CreateResource("InterfaceOutput");

        Graph.AddPass("Forward.Shadows", {SceneInputs}, {ShadowMaps}, [&]()
        {
            return Context.Shadows->Record(*Context.CommandList, *Context.Batches, *Context.ShadowCasters, *Context.Instances);
        });
        Graph.AddPass("Forward.DepthPrepass", {SceneInputs, ShadowMaps}, {MainDepth}, [&]()
        {
            float Planes[6][4];
            InstanceScene::BuildPlanes(reinterpret_cast<const float*>(GLMAdapter::ValuePtr(ViewProjection)), Planes);
            if (!Context.Instances->Cull(*Context.CommandList, Planes, 0, nullptr))
            {
                return false;
            }
            Context.CommandList->BeginRenderPass(*Context.SceneColor, Context.DepthBuffer, Context.ClearColor, false, true);
            Context.CommandList->SetViewport({0.0F, 0.0F, Width, Height, 0.0F, 1.0F});
            Context.CommandList->SetScissor(Window);
            for (const uint32 Index : DepthGroups)
            {
                const InstanceGroup& Group = Groups[Index];
                RHIPipeline* DepthPipeline = Group.bTwoSided ? Context.DepthPrepassTwoSidedPipeline : Context.DepthPrepassPipeline;
                if (Group.Surface == EMaterialSurface::Cutout)
                {
                    if (Group.Batch->DepthPipeline == nullptr)
                    {
                        Log::Error("Cutout material is missing its depth pipeline");
                        Context.CommandList->EndRenderPass();
                        return false;
                    }
                    DepthPipeline = Group.Batch->DepthPipeline.get();
                }

                Context.Instances->Draw(
                    *Context.CommandList,
                    Index,
                    *DepthPipeline,
                    *Context.ConstantBuffer,
                    Index * Context.ConstantAlignment);
            }
            Context.CommandList->EndRenderPass();
            return true;
        });

        Graph.AddPass("Forward.Scene", {SceneInputs, ShadowMaps, MainDepth}, {SceneColor}, [&]()
        {
            if (!TraceSkyBackground(Context))
            {
                return false;
            }

            Context.CommandList->BeginRenderPass(*Context.SceneColor, Context.DepthBuffer, Context.ClearColor, true, false);
            Context.CommandList->SetViewport({0.0F, 0.0F, Width, Height, 0.0F, 1.0F});
            Context.CommandList->SetScissor(Window);
            if (!DrawSkyBackground(Context))
            {
                return false;
            }
            for (const uint32 Index : DepthGroups)
            {
                DrawShaded(Index);
            }
            for (const uint32 Index : TranslucentGroups)
            {
                DrawShaded(Index);
            }
            Context.CommandList->EndRenderPass();
            return true;
        });

        float InverseViewProjectionValues[16];
        std::memcpy(InverseViewProjectionValues, GLMAdapter::ValuePtr(InverseViewProjection), sizeof(InverseViewProjectionValues));
        float ViewProjectionValues[16];
        std::memcpy(ViewProjectionValues, GLMAdapter::ValuePtr(ViewProjection), sizeof(ViewProjectionValues));
        float UnjitteredViewProjectionValues[16];
        std::memcpy(UnjitteredViewProjectionValues, GLMAdapter::ValuePtr(UnjitteredViewProjection), sizeof(UnjitteredViewProjectionValues));
        const float* PreviousViewProjection = Context.PreviousViewProjection != nullptr ? Context.PreviousViewProjection : UnjitteredViewProjectionValues;
        const float CameraPositionValues[3] = {CameraPosition.x, CameraPosition.y, CameraPosition.z};
        Graph.AddPass("Forward.Post", {SceneColor, MainDepth}, {BackBuffer}, [&]()
        {
            return Context.Post->Draw(
                *Context.CommandList,
                Context.SwapChain->GetCurrentBackBuffer(),
                *Context.DepthBuffer,
                *Context.ConstantBuffer,
                *Context.Instances,
                InverseViewProjectionValues,
                PreviousViewProjection,
                UnjitteredViewProjectionValues,
                CameraPositionValues,
                Context.SwapChain->GetWidth(),
                Context.SwapChain->GetHeight(),
                Context.ConstantAlignment,
                Context.FrameDeltaTime,
                Context.InterfaceState);
        });
        Graph.AddPass("Forward.UI", {BackBuffer}, {InterfaceOutput}, [&]()
        {
            if (Context.Interface != nullptr)
            {
                Context.Interface->Draw(*Context.CommandList, Context.SwapChain->GetCurrentBackBuffer(), Context.bInterfaceActive);
            }
            return true;
        });

        std::string GraphError;
        const bool bExecuted = Graph.Execute(&GraphError);
        if (!bExecuted)
        {
            Log::Error("{}", GraphError);
            return false;
        }

        if (Context.StoredViewProjection != nullptr)
        {
            std::memcpy(Context.StoredViewProjection, UnjitteredViewProjectionValues, sizeof(UnjitteredViewProjectionValues));
        }

        return true;
    }
}
