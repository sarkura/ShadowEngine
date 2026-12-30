#include "ThirdPartyAdapter/Mathematics/Public/GLMAdapter.h"
#include "Framework/Render/Public/BlinnPhongRenderPass.h"

#include "Framework/Render/Public/InstanceScene.h"
#include "Framework/Asset/Public/AssetManager.h"
#include "Framework/Asset/Public/MeshAsset.h"
#include "Framework/Common/Public/Log.h"
#include "Framework/Material/Public/Material.h"
#include "Framework/Material/Public/MaterialInstance.h"
#include "Framework/Material/Public/MaterialParameter.h"
#include "Framework/RHI/Public/RHIBuffer.h"
#include "Framework/RHI/Public/RHICommandList.h"
#include "Framework/RHI/Public/RHIDevice.h"
#include "Framework/Render/Public/RenderGraph.h"
#include "Framework/Render/Public/UIRender.h"
#include "Framework/RHI/Public/RHISwapChain.h"
#include "Framework/RHI/Public/RHIPipelineLayout.h"
#include "Framework/Shader/Public/ShaderManager.h"


#include <array>
#include <cstring>
#include <map>
#include <string>
#include <vector>

namespace ShadowEngine
{
    namespace
    {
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

    bool BlinnPhongRenderPass::Execute(const RenderQueue& Queue, const RenderPassContext& Context)
    {
        static_assert(sizeof(GpuObjectConstants) == 448);
        static_assert(sizeof(GpuObjectConstants) <= 1024);
        if (Context.Device == nullptr || Context.SwapChain == nullptr || Context.CommandList == nullptr ||
            Context.ConstantBuffer == nullptr || Context.DepthBuffer == nullptr || Context.Assets == nullptr ||
            Context.Shaders == nullptr || Context.View == nullptr || Context.Batches == nullptr ||
            Context.TextureDescriptors == nullptr || Context.Samplers == nullptr || Context.Instances == nullptr)
        {
            return false;
        }

        const std::vector<RenderItem>& Items = Queue.GetItems();
        if (!Context.Instances->Build(Items, *Context.Batches, *Context.Assets, nullptr, nullptr))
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
        const Mat4 Projection = Camera::Projection(Aspect);
        const Mat4 ViewProjection = Projection * View;
        const Vec3 CameraPosition = Context.View->GetPosition();

        DirectLightRenderProxy Light{};
        if (Context.DirectLights != nullptr && !Context.DirectLights->empty())
        {
            Light = Context.DirectLights->front();
        }

        std::vector<uint8> Constants(Groups.size() * Context.ConstantAlignment);
        for (size_t Index = 0; Index < Groups.size(); ++Index)
        {
            const RenderItem& Item = Items[Groups[Index].SourceItem];
            const MeshAsset* Mesh = Context.Assets->ResolveMesh(Item.Mesh);
            const MaterialInstance* Instance = Context.Assets->ResolveMaterialInstance(Item.Material);
            const Material* BoundMaterial = Instance == nullptr ? nullptr : Context.Assets->ResolveMaterial(Instance->GetBaseMaterial());
            const ShaderHandle* Shader = BoundMaterial == nullptr ? nullptr : BoundMaterial->FindShader("BlinnPhongRenderer");
            if (Mesh == nullptr || Instance == nullptr || Shader == nullptr ||
                Context.Shaders->GetVertexShader(*Shader) == nullptr ||
                Context.Shaders->GetPixelShader(*Shader) == nullptr ||
                FindMeshBatch(*Context.Batches, Item.Mesh, Item.Section) == nullptr)
            {
                Log::Error("Render item is missing a mesh, material, or shader");
                return false;
            }

            const MaterialParameterBlock* Parameter = Instance->FindParameters("BlinnPhongRenderer");
            GpuObjectConstants Slot{};
            std::memcpy(Slot.ViewProjection, GLMAdapter::ValuePtr(ViewProjection), sizeof(Slot.ViewProjection));
            std::memcpy(Slot.World, Item.World, sizeof(Slot.World));
            std::memcpy(Slot.NormalMatrix, Item.NormalMatrix, sizeof(Slot.NormalMatrix));
            Slot.CameraPosition[0] = CameraPosition.x;
            Slot.CameraPosition[1] = CameraPosition.y;
            Slot.CameraPosition[2] = CameraPosition.z;
            Slot.LightDirection[0] = Light.Direction[0];
            Slot.LightDirection[1] = Light.Direction[1];
            Slot.LightDirection[2] = Light.Direction[2];
            Slot.LightColor[0] = Light.Color[0];
            Slot.LightColor[1] = Light.Color[1];
            Slot.LightColor[2] = Light.Color[2];
            Slot.LightColor[3] = Light.Intensity;
            std::memcpy(Slot.PreviousViewProjection, Slot.ViewProjection, sizeof(Slot.PreviousViewProjection));
            std::memcpy(Slot.PreviousWorld, Slot.World, sizeof(Slot.PreviousWorld));
            std::memcpy(Slot.UnjitteredViewProjection, Slot.ViewProjection, sizeof(Slot.UnjitteredViewProjection));
            Slot.DirectLightBuffer = Context.DirectLightBuffer;
            Slot.DirectLightCount = Context.DirectLightCount;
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
                Batch->Layout.WriteDescriptors(Destination, TextureIndices, SamplerDescriptor);
            }
        }
        if (!Constants.empty() && !Context.ConstantBuffer->Update(0, Constants))
        {
            Log::Error("Failed to write scene constants");
            return false;
        }

        RenderGraph Graph;
        const RenderGraphResource SceneInputs = Graph.ImportResource("SceneInputs");
        const RenderGraphResource SceneOutput = Graph.CreateResource("SceneOutput");
        const RenderGraphResource InterfaceOutput = Graph.CreateResource("InterfaceOutput");

        Graph.AddPass("BlinnPhong.Scene", {SceneInputs}, {SceneOutput}, [&]()
        {
            float Planes[6][4];
            InstanceScene::BuildPlanes(reinterpret_cast<const float*>(GLMAdapter::ValuePtr(ViewProjection)), Planes);
            if (!Context.Instances->Cull(*Context.CommandList, Planes, 0, nullptr))
            {
                return false;
            }
            Context.CommandList->BeginRenderPass(Context.SwapChain->GetCurrentBackBuffer(), Context.DepthBuffer, Context.ClearColor);
            Context.CommandList->SetViewport({0.0F, 0.0F, Width, Height, 0.0F, 1.0F});
            Context.CommandList->SetScissor({
                0,
                0,
                static_cast<int32>(Context.SwapChain->GetWidth()),
                static_cast<int32>(Context.SwapChain->GetHeight())});
            for (uint32 Index = 0; Index < static_cast<uint32>(Groups.size()); ++Index)
            {
                Context.Instances->Draw(
                    *Context.CommandList,
                    Index,
                    *Groups[Index].Batch->Pipeline,
                    *Context.ConstantBuffer,
                    Index * Context.ConstantAlignment);
            }
            Context.CommandList->EndRenderPass();
            return true;
        });
        Graph.AddPass("BlinnPhong.UI", {SceneOutput}, {InterfaceOutput}, [&]()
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
        return true;
    }
}
