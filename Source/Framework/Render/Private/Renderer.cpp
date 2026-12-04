#include "ThirdPartyAdapter/Mathematics/Public/GLMAdapter.h"
#include "Framework/Render/Public/Renderer.h"

#include "Framework/Asset/Public/AssetManager.h"
#include "Framework/Asset/Public/MeshAsset.h"
#include "Framework/Asset/Public/TextureAsset.h"
#include "Framework/Common/Public/Log.h"
#include "Framework/Config/Public/ConfigManager.h"
#include "Framework/UI/Public/UIManager.h"
#include "Framework/Material/Public/Material.h"
#include "Framework/Material/Public/MaterialInstance.h"
#include "Framework/Material/Public/MaterialParameter.h"
#include "Framework/Render/Public/RenderPass.h"
#include "Framework/Render/Public/RenderQueue.h"
#include "Framework/RHI/Public/RHIDevice.h"
#include "Framework/RHI/Public/RHIPipelineLayout.h"
#include "Framework/RHI/Public/RHISwapChain.h"
#include "Framework/Shader/Public/ShaderManager.h"


#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <map>
#include <format>
#include <limits>
#include <span>
#include <string>
#include <vector>

namespace ShadowEngine
{
    namespace
    {
        std::span<const uint8> AsBytes(const void* Data, size_t Size)
        {
            return {static_cast<const uint8*>(Data), Size};
        }

        void BuildFrustumPlanes(const Mat4& ViewProjection, float Planes[6][4])
        {
            const Vec4 Row0(ViewProjection[0][0], ViewProjection[1][0], ViewProjection[2][0], ViewProjection[3][0]);
            const Vec4 Row1(ViewProjection[0][1], ViewProjection[1][1], ViewProjection[2][1], ViewProjection[3][1]);
            const Vec4 Row2(ViewProjection[0][2], ViewProjection[1][2], ViewProjection[2][2], ViewProjection[3][2]);
            const Vec4 Row3(ViewProjection[0][3], ViewProjection[1][3], ViewProjection[2][3], ViewProjection[3][3]);
            const Vec4 Raw[6] = {
                Row3 + Row0,
                Row3 - Row0,
                Row3 + Row1,
                Row3 - Row1,
                Row2,
                Row3 - Row2,
            };
            for (uint32 Index = 0; Index < 6; ++Index)
            {
                const float Length = GLMAdapter::Length(Vec3(Raw[Index]));
                const Vec4 Plane = Length > 0.0001F ? Raw[Index] / Length : Raw[Index];
                Planes[Index][0] = Plane.x;
                Planes[Index][1] = Plane.y;
                Planes[Index][2] = Plane.z;
                Planes[Index][3] = Plane.w;
            }
        }

        bool SphereIntersectsFrustum(const float Planes[6][4], const Vec3& Center, float Radius)
        {
            for (uint32 Index = 0; Index < 6; ++Index)
            {
                const Vec3 Normal(Planes[Index][0], Planes[Index][1], Planes[Index][2]);
                if (GLMAdapter::Dot(Normal, Center) + Planes[Index][3] < -Radius)
                {
                    return false;
                }
            }

            return true;
        }

        void WorldBounds(const float World[16], const float LocalMin[3], const float LocalMax[3], Vec3& OutMin, Vec3& OutMax)
        {
            const Mat4 Matrix = GLMAdapter::MakeMat4(World);
            const Vec3 Corner(LocalMin[0], LocalMin[1], LocalMin[2]);
            const Vec3 Opposite(LocalMax[0], LocalMax[1], LocalMax[2]);
            OutMin = Vec3(std::numeric_limits<float>::max());
            OutMax = Vec3(std::numeric_limits<float>::lowest());
            for (int X = 0; X < 2; ++X)
            {
                for (int Y = 0; Y < 2; ++Y)
                {
                    for (int Z = 0; Z < 2; ++Z)
                    {
                        const Vec3 Local(X == 0 ? Corner.x : Opposite.x, Y == 0 ? Corner.y : Opposite.y, Z == 0 ? Corner.z : Opposite.z);
                        const Vec3 Point = Vec3(Matrix * Vec4(Local, 1.0F));
                        OutMin = GLMAdapter::Min(OutMin, Point);
                        OutMax = GLMAdapter::Max(OutMax, Point);
                    }
                }
            }
        }

        bool AabbIntersectsFrustum(const float Planes[6][4], const Vec3& Min, const Vec3& Max)
        {
            const Vec3 Center = (Min + Max) * 0.5F;
            const Vec3 Extent = (Max - Min) * 0.5F;
            for (uint32 Index = 0; Index < 6; ++Index)
            {
                const Vec3 Normal(Planes[Index][0], Planes[Index][1], Planes[Index][2]);
                const Vec3 Positive(
                    Normal.x >= 0.0F ? Extent.x : -Extent.x,
                    Normal.y >= 0.0F ? Extent.y : -Extent.y,
                    Normal.z >= 0.0F ? Extent.z : -Extent.z);
                if (GLMAdapter::Dot(Normal, Center + Positive) + Planes[Index][3] < 0.0F)
                {
                    return false;
                }
            }

            return true;
        }
    }

    bool Renderer::CollectVisibleItems(const RenderItemFilter& Filter, RenderQueue& Queue)
    {
        FrameFrustum = {};
        if (Assets == nullptr || SwapChain == nullptr)
        {
            return false;
        }

        if (!FillRenderQueue(SceneProxy, Filter, *Assets, GetName(), MeshBatches, Queue))
        {
            return false;
        }

        const uint32 Width = SwapChain->GetWidth();
        const uint32 Height = SwapChain->GetHeight();
        if (Width == 0 || Height == 0)
        {
            return true;
        }

        const float Aspect = static_cast<float>(Width) / static_cast<float>(Height);
        const Mat4 Projection = GLMAdapter::PerspectiveRH_ZO(GLMAdapter::Radians(45.0F), Aspect, 0.1F, 100.0F);
        BuildFrustumPlanes(Projection * ViewCamera.ViewMatrix(), FrameFrustum.Planes);
        FrameFrustum.bValid = true;

        std::vector<RenderItem> Visible;
        Visible.reserve(Queue.GetItems().size());
        for (const RenderItem& Item : Queue.GetItems())
        {
            const MeshAsset* Mesh = Assets->ResolveMesh(Item.Mesh);
            if (Mesh == nullptr || Item.Section >= Mesh->GetSections().size())
            {
                Visible.push_back(Item);
                continue;
            }

            const MeshSection& Section = Mesh->GetSections()[Item.Section];
            Vec3 Min;
            Vec3 Max;
            WorldBounds(Item.World, Section.BoundsMin, Section.BoundsMax, Min, Max);
            if (AabbIntersectsFrustum(FrameFrustum.Planes, Min, Max))
            {
                Visible.push_back(Item);
            }
        }
        Queue.Assign(std::move(Visible));
        return true;
    }

    void Renderer::SelectVisiblePointLights(uint32 Limit, std::vector<PointLightRenderProxy>& Out) const
    {
        Out.clear();
        if (!FrameFrustum.bValid)
        {
            return;
        }

        for (const PointLightRenderProxy& Light : SceneProxy.PointLights)
        {
            const Vec3 Center(Light.Position[0], Light.Position[1], Light.Position[2]);
            if (SphereIntersectsFrustum(FrameFrustum.Planes, Center, Light.Radius))
            {
                Out.push_back(Light);
            }
        }

        if (Out.size() <= Limit)
        {
            return;
        }

        std::string Dropped;
        for (size_t Index = Limit; Index < Out.size(); ++Index)
        {
            if (!Dropped.empty())
            {
                Dropped += ", ";
            }
            Dropped += std::to_string(Out[Index].Index);
        }
        const std::string Message = std::format(
            "View contains {} point lights and keeps the first {}. Dropped {}",
            Out.size(),
            Limit,
            Dropped);
        static std::string LoggedPointLights;
        if (LoggedPointLights != Message)
        {
            Log::Warning("{}", Message);
            LoggedPointLights = Message;
        }
        Out.resize(Limit);
    }

    void Renderer::SelectVisibleAreaLights(uint32 Limit, std::vector<AreaLightRenderProxy>& Out) const
    {
        Out.clear();
        if (!FrameFrustum.bValid)
        {
            return;
        }

        for (const AreaLightRenderProxy& Light : SceneProxy.AreaLights)
        {
            const float HalfDiagonal = 0.5F * std::sqrt(Light.Width * Light.Width + Light.Height * Light.Height);
            const float Radius = std::max(Light.Radius + HalfDiagonal, 0.15F);
            const Vec3 Center(Light.Position[0], Light.Position[1], Light.Position[2]);
            if (SphereIntersectsFrustum(FrameFrustum.Planes, Center, Radius))
            {
                Out.push_back(Light);
            }
        }

        if (Out.size() <= Limit)
        {
            return;
        }

        std::string Dropped;
        for (size_t Index = Limit; Index < Out.size(); ++Index)
        {
            if (!Dropped.empty())
            {
                Dropped += ", ";
            }
            Dropped += std::to_string(Out[Index].Index);
        }
        const std::string Message = std::format(
            "View contains {} area lights and keeps the first {}. Dropped {}",
            Out.size(),
            Limit,
            Dropped);
        static std::string LoggedAreaLights;
        if (LoggedAreaLights != Message)
        {
            Log::Warning("{}", Message);
            LoggedAreaLights = Message;
        }
        Out.resize(Limit);
    }

    Renderer::~Renderer()
    {
        Finalize();
    }

    bool Renderer::RenderFrame()
    {
        if (Assets == nullptr || ShaderLibrary == nullptr || Device == nullptr || SwapChain == nullptr ||
            DepthBuffer == nullptr || CommandList == nullptr || ConstantBuffer == nullptr || FramePass == nullptr)
        {
            return false;
        }

        UIManager::Get().BeginFrame();

        if (!CollectVisibleItems(ItemFilter, DrawQueue))
        {
            return false;
        }

        bDirectLightGpuReady = false;
        if (!PrepareFrame())
        {
            return false;
        }

        if (!bDirectLightGpuReady)
        {
            DirectLightGpu.resize(SceneProxy.DirectLights.size());
            for (size_t Index = 0; Index < SceneProxy.DirectLights.size(); ++Index)
            {
                const DirectLightRenderProxy& Light = SceneProxy.DirectLights[Index];
                GpuDirectLight& Record = DirectLightGpu[Index];
                Record = {};
                Record.Direction[0] = Light.Direction[0];
                Record.Direction[1] = Light.Direction[1];
                Record.Direction[2] = Light.Direction[2];
                Record.Direction[3] = Light.bAtmosphere ? 1.0F : 0.0F;
                Record.Color[0] = Light.Color[0];
                Record.Color[1] = Light.Color[1];
                Record.Color[2] = Light.Color[2];
                Record.Color[3] = Light.Intensity;
            }
        }

        if (!UploadDirectLights())
        {
            return false;
        }

        std::string Error;
        if (!Interface.Ensure(*Device, *ShaderLibrary, &Error))
        {
            Log::Error("{}", Error);
            return false;
        }

        RenderPassContext Context;
        PopulateContext(Context);
        CommandList->Begin();
        const bool bRecorded = FramePass->Execute(DrawQueue, Context);
        CommandList->End();
        if (!bRecorded)
        {
            return false;
        }

        Device->SubmitCommandList(*CommandList);
        if (!SwapChain->Present())
        {
            Device->WaitIdle();
            return false;
        }
        Device->WaitIdle();

        StoreFrameHistory();
        return true;
    }

    bool Renderer::UploadDirectLights()
    {
        static_assert(sizeof(GpuDirectLight) == 304);
        const uint32 Count = static_cast<uint32>(DirectLightGpu.size());
        const uint32 Elements = std::max(Count, 1u);
        constexpr uint32 Stride = sizeof(GpuDirectLight);
        std::string Error;
        if (DirectLightBuffer == nullptr || DirectLightCapacity < Elements)
        {
            std::unique_ptr<RHIBuffer> Next = Device->CreateStructuredBuffer(Elements, Stride, &Error);
            if (Next == nullptr)
            {
                Log::Error("{}", Error);
                return false;
            }

            if (DirectLightBufferIndex == 0xffffffff)
            {
                if (!Device->CreateBufferShaderResourceView(*Next, Elements, Stride, DirectLightBufferIndex, &Error))
                {
                    Log::Error("{}", Error);
                    return false;
                }
            }
            else if (!Device->UpdateBufferShaderResourceView(*Next, Elements, Stride, DirectLightBufferIndex, &Error))
            {
                Log::Error("{}", Error);
                return false;
            }

            DirectLightBuffer = std::move(Next);
            DirectLightCapacity = Elements;
        }

        GpuDirectLight Empty{};
        const uint8* Data = DirectLightGpu.empty()
            ? reinterpret_cast<const uint8*>(&Empty)
            : reinterpret_cast<const uint8*>(DirectLightGpu.data());
        const uint32 Bytes = (DirectLightGpu.empty() ? 1u : Count) * Stride;
        if (!DirectLightBuffer->Update(0, {Data, Bytes}))
        {
            Log::Error("Failed to upload directional lights");
            return false;
        }

        DirectLightCount = Count;
        return true;
    }

    bool Renderer::PrepareFrame()
    {
        return true;
    }

    void Renderer::PopulateContext(RenderPassContext& Context)
    {
        Context.Device = Device;
        Context.SwapChain = SwapChain;
        Context.CommandList = CommandList.get();
        Context.ConstantBuffer = ConstantBuffer.get();
        Context.DepthBuffer = DepthBuffer.get();
        Context.Assets = Assets;
        Context.Shaders = ShaderLibrary;
        Context.View = &ViewCamera;
        Context.Batches = &MeshBatches;
        Context.TextureDescriptors = &TextureDescriptors;
        Context.Samplers = &GpuSamplers;
        Context.DirectLights = &SceneProxy.DirectLights;
        Context.DirectLightBuffer = DirectLightBufferIndex;
        Context.DirectLightCount = DirectLightCount;
        Context.ClearColor = ClearColor;
        Context.ConstantCapacity = ConstantCapacity;
        Context.ConstantAlignment = ConstantAlignment;
        Context.FrameDeltaTime = FrameDeltaTime;
        Context.Interface = &Interface;
    }

    void Renderer::StoreFrameHistory()
    {
    }

    ERHIFormat Renderer::GetSceneColorFormat() const
    {
        return SwapChain != nullptr ? SwapChain->GetFormat() : ERHIFormat::R8G8B8A8_UNorm;
    }

    bool Renderer::Initialize(
        RHIDevice& InDevice,
        RHISwapChain& InSwapChain,
        ShaderManager& Shaders,
        AssetManager& InAssets,
        const Scene& InScene,
        const RHIColor& InClearColor,
        std::string* ErrorMessage)
    {
        Device = &InDevice;
        SwapChain = &InSwapChain;
        Assets = &InAssets;
        ShaderLibrary = &Shaders;
        ClearColor = InClearColor;
        Sync(InScene);

        std::vector<MeshHandle> UniqueMeshes;
        for (const MeshRenderProxy& Proxy : SceneProxy.Meshes)
        {
            if (!Proxy.Mesh.IsValid())
            {
                continue;
            }

            bool bUploaded = false;
            for (const MeshHandle& Existing : UniqueMeshes)
            {
                if (Existing.Index == Proxy.Mesh.Index)
                {
                    bUploaded = true;
                    break;
                }
            }
            if (!bUploaded)
            {
                UniqueMeshes.push_back(Proxy.Mesh);
            }
        }

        if (UniqueMeshes.empty())
        {
            SetErrorMessage(ErrorMessage, "Scene has no mesh asset");
            return false;
        }

        for (const MeshHandle& Mesh : UniqueMeshes)
        {
            if (!UploadMesh(Shaders, Mesh, ErrorMessage))
            {
                return false;
            }
        }

        uint32 DrawCount = 0;
        for (const MeshRenderProxy& Proxy : SceneProxy.Meshes)
        {
            const MeshAsset* Mesh = Assets->ResolveMesh(Proxy.Mesh);
            if (Mesh != nullptr)
            {
                DrawCount += static_cast<uint32>(Mesh->GetSections().size());
            }
        }
        ConstantCapacity = DrawCount == 0 ? 1 : DrawCount;
        ConstantBuffer = InDevice.CreateConstantBuffer(ConstantCapacity * ConstantAlignment, ErrorMessage);
        if (ConstantBuffer == nullptr)
        {
            return false;
        }

        if (!Resize(InSwapChain.GetWidth(), InSwapChain.GetHeight(), ErrorMessage))
        {
            return false;
        }

        if (DrawsSkyBackground() && !UploadEnvironment(Shaders, ErrorMessage))
        {
            return false;
        }

        CommandList = InDevice.CreateCommandList(ErrorMessage);
        return CommandList != nullptr;
    }

    bool Renderer::Resize(uint32 Width, uint32 Height, std::string* ErrorMessage)
    {
        if (Device == nullptr)
        {
            SetErrorMessage(ErrorMessage, "Renderer is not initialized");
            return false;
        }

        auto NewDepth = Device->CreateDepthTexture(Width, Height, ErrorMessage);
        if (NewDepth == nullptr)
        {
            return false;
        }

        DepthBuffer = std::move(NewDepth);
        return true;
    }

    bool Renderer::UploadMesh(ShaderManager& Shaders, MeshHandle Handle, std::string* ErrorMessage)
    {
        const MeshAsset* Found = Assets->ResolveMesh(Handle);
        if (Found == nullptr)
        {
            SetErrorMessage(ErrorMessage, "Mesh handle is invalid");
            return false;
        }

        const MeshAsset& Mesh = *Found;
        if (Mesh.GetSections().empty())
        {
            SetErrorMessage(ErrorMessage, "Mesh has no sections: " + Mesh.GetPath().generic_string());
            return false;
        }

        const std::vector<MeshSection>& Sections = Mesh.GetSections();
        for (uint32 SectionIndex = 0; SectionIndex < static_cast<uint32>(Sections.size()); ++SectionIndex)
        {
            const MeshSection& Section = Sections[SectionIndex];
            const MaterialInstance* Instance = Assets->ResolveMaterialInstance(Section.Material);
            const Material* Material = Instance == nullptr ? nullptr : Assets->ResolveMaterial(Instance->GetBaseMaterial());
            if (Material == nullptr)
            {
                SetErrorMessage(ErrorMessage, "Mesh section has no material: " + Mesh.GetPath().generic_string());
                return false;
            }

            const ShaderHandle* Shader = Material->FindShader(GetName());
            if (Shader == nullptr)
            {
                continue;
            }

            if (!Shaders.LoadShaders(*Device, *Shader, ErrorMessage))
            {
                return false;
            }

            const std::vector<MeshVertex>& Vertices = Section.Vertices;
            const std::vector<uint32>& Indices = Section.Indices;
            if (Vertices.empty() || Indices.empty())
            {
                SetErrorMessage(ErrorMessage, "Mesh section has no triangles: " + Mesh.GetPath().generic_string());
                return false;
            }

            MeshBatch Batch;
            Batch.Mesh = Handle;
            Batch.Section = SectionIndex;
            Batch.VertexShader = Shaders.GetVertexShader(*Shader);
            Batch.PixelShader = Shaders.GetPixelShader(*Shader);
            if (Batch.VertexShader == nullptr || Batch.PixelShader == nullptr)
            {
                SetErrorMessage(ErrorMessage, "Material shader is not loaded: " + Mesh.GetPath().generic_string());
                return false;
            }

            RHIBufferDesc VertexDesc;
            VertexDesc.Stride = sizeof(MeshVertex);
            VertexDesc.Data = AsBytes(Vertices.data(), Vertices.size() * sizeof(MeshVertex));
            Batch.VertexBuffer = Device->CreateVertexBuffer(VertexDesc, ErrorMessage);
            if (Batch.VertexBuffer == nullptr)
            {
                return false;
            }

            if (Section.Meshlets.empty())
            {
                SetErrorMessage(ErrorMessage, "Mesh section has no meshlets: " + Mesh.GetPath().generic_string());
                return false;
            }

            struct GpuMeshlet
            {
                uint32 VertexOffset = 0;
                uint32 VertexCount = 0;
                uint32 PrimitiveOffset = 0;
                uint32 PrimitiveCount = 0;
                float CenterX = 0.0F;
                float CenterY = 0.0F;
                float CenterZ = 0.0F;
                float Radius = 0.0F;
            };
            static_assert(sizeof(GpuMeshlet) == 32);

            std::vector<uint32> VertexIds;
            std::vector<uint32> PrimitiveIndices;
            std::vector<GpuMeshlet> GpuMeshlets;
            GpuMeshlets.reserve(Section.Meshlets.size());
            uint32 CoveredIndices = 0;
            for (const Meshlet& MeshletData : Section.Meshlets)
            {
                if (MeshletData.IndexCount == 0 || MeshletData.IndexCount % 3 != 0 || MeshletData.IndexCount / 3 > 124 ||
                    MeshletData.IndexOffset + MeshletData.IndexCount > Indices.size())
                {
                    SetErrorMessage(ErrorMessage, "Meshlet range is outside the index buffer: " + Mesh.GetPath().generic_string());
                    return false;
                }

                std::vector<uint32> Unique;
                Unique.reserve(MeshletData.VertexCount);
                GpuMeshlet Record;
                Record.VertexOffset = static_cast<uint32>(VertexIds.size());
                Record.PrimitiveOffset = static_cast<uint32>(PrimitiveIndices.size());
                Record.PrimitiveCount = MeshletData.IndexCount / 3;
                Record.CenterX = MeshletData.Center[0];
                Record.CenterY = MeshletData.Center[1];
                Record.CenterZ = MeshletData.Center[2];
                Record.Radius = MeshletData.Radius;
                for (uint32 Index = 0; Index < MeshletData.IndexCount; ++Index)
                {
                    const uint32 Global = Indices[MeshletData.IndexOffset + Index];
                    if (Global >= Vertices.size())
                    {
                        SetErrorMessage(ErrorMessage, "Meshlet index is outside the vertex buffer: " + Mesh.GetPath().generic_string());
                        return false;
                    }

                    uint32 Local = 0;
                    bool bFound = false;
                    for (uint32 Slot = 0; Slot < Unique.size(); ++Slot)
                    {
                        if (Unique[Slot] == Global)
                        {
                            Local = Slot;
                            bFound = true;
                            break;
                        }
                    }
                    if (!bFound)
                    {
                        if (Unique.size() >= 64)
                        {
                            SetErrorMessage(ErrorMessage, "Meshlet has more than 64 vertices: " + Mesh.GetPath().generic_string());
                            return false;
                        }
                        Local = static_cast<uint32>(Unique.size());
                        Unique.push_back(Global);
                    }
                    PrimitiveIndices.push_back(Local);
                }
                Record.VertexCount = static_cast<uint32>(Unique.size());
                VertexIds.insert(VertexIds.end(), Unique.begin(), Unique.end());
                GpuMeshlets.push_back(Record);
                CoveredIndices += MeshletData.IndexCount;
            }
            if (CoveredIndices != Indices.size() || VertexIds.empty() || PrimitiveIndices.empty())
            {
                SetErrorMessage(ErrorMessage, "Meshlets do not cover the index buffer: " + Mesh.GetPath().generic_string());
                return false;
            }

            const auto CreateRawBuffer = [&](const void* Data, uint32 Size, uint32 Stride) -> std::unique_ptr<RHIBuffer>
            {
                RHIBufferDesc BufferDesc;
                BufferDesc.Stride = Stride;
                BufferDesc.Data = AsBytes(Data, Size);
                return Device->CreateVertexBuffer(BufferDesc, ErrorMessage);
            };
            Batch.MeshletVertexIds = CreateRawBuffer(VertexIds.data(), static_cast<uint32>(VertexIds.size() * sizeof(uint32)), sizeof(uint32));
            Batch.MeshletIndices = CreateRawBuffer(
                PrimitiveIndices.data(),
                static_cast<uint32>(PrimitiveIndices.size() * sizeof(uint32)),
                sizeof(uint32));
            Batch.Meshlets = CreateRawBuffer(GpuMeshlets.data(), static_cast<uint32>(GpuMeshlets.size() * sizeof(GpuMeshlet)), sizeof(GpuMeshlet));
            if (Batch.MeshletVertexIds == nullptr || Batch.MeshletIndices == nullptr || Batch.Meshlets == nullptr)
            {
                return false;
            }
            Batch.MeshletCount = static_cast<uint32>(GpuMeshlets.size());

            constexpr RHIInputElement InputLayout[] = {
                {"POSITION", 0, 0, ERHIVertexFormat::Float32x3},
                {"NORMAL", 0, 12, ERHIVertexFormat::Float32x3},
                {"COLOR", 0, 24, ERHIVertexFormat::Float32x3},
                {"TEXCOORD", 0, 36, ERHIVertexFormat::Float32x2},
            };

            const ShaderReflection* VertexReflection = Shaders.GetReflection(*Shader, ERHIShaderStage::Vertex);
            const ShaderReflection* PixelReflection = Shaders.GetReflection(*Shader, ERHIShaderStage::Pixel);
            if (VertexReflection == nullptr || PixelReflection == nullptr)
            {
                SetErrorMessage(ErrorMessage, "Shader reflection is missing: " + Mesh.GetPath().generic_string());
                return false;
            }

            Batch.Layout = RHIPipelineLayout::FromReflection(*VertexReflection, *PixelReflection);
            Batch.Surface = Instance->FindSurface(GetName());
            Batch.bTwoSided = Instance->FindTwoSided(GetName());
            const bool bDeferred = std::strcmp(GetName(), "DeferredRenderer") == 0;

            RHIShader* SurfaceMesh = Shaders.LoadStandalone(
                *Device,
                "Mesh/SurfaceMesh.slang",
                "MeshMain",
                ERHIShaderStage::Mesh,
                ErrorMessage);
            if (SurfaceMesh == nullptr)
            {
                return false;
            }

            RHIGraphicsPipelineDesc PipelineDesc;
            PipelineDesc.MeshShader = SurfaceMesh;
            PipelineDesc.PixelShader = Batch.PixelShader;
            PipelineDesc.Layout = &Batch.Layout;
            PipelineDesc.RenderTargetFormats[0] = GetSceneColorFormat();
            PipelineDesc.Topology = ERHIPrimitiveTopology::TriangleList;
            PipelineDesc.InputLayout = InputLayout;
            PipelineDesc.bEnableDepth = true;
            PipelineDesc.Cull = Batch.bTwoSided ? ERHICullMode::None : ERHICullMode::Back;
            PipelineDesc.bFrontCounterClockwise = true;
            if (bDeferred && Batch.Surface != EMaterialSurface::Translucent)
            {
                PipelineDesc.RenderTargetFormats[0] = ERHIFormat::R8G8B8A8_UNorm;
                PipelineDesc.RenderTargetFormats[1] = ERHIFormat::R16G16B16A16_Float;
                PipelineDesc.RenderTargetFormats[2] = ERHIFormat::R8G8B8A8_UNorm;
                PipelineDesc.RenderTargetCount = 3;
                PipelineDesc.bWriteDepth = true;
                PipelineDesc.DepthFormat = ERHIFormat::D32_Float;
            }
            else if (bDeferred)
            {
                PipelineDesc.bWriteDepth = false;
                PipelineDesc.bDepthLessEqual = true;
                PipelineDesc.bAlphaBlend = true;
                PipelineDesc.DepthFormat = ERHIFormat::D32_Float;
            }
            else if (UsesDepthPrepass())
            {
                PipelineDesc.bWriteDepth = false;
                PipelineDesc.DepthFormat = ERHIFormat::D32_Float;
                if (Batch.Surface == EMaterialSurface::Translucent)
                {
                    PipelineDesc.bDepthLessEqual = true;
                    PipelineDesc.bAlphaBlend = true;
                }
                else
                {
                    PipelineDesc.bDepthEqual = true;
                }
            }
            Batch.Pipeline = Device->CreateGraphicsPipeline(PipelineDesc, ErrorMessage);
            if (Batch.Pipeline == nullptr)
            {
                return false;
            }

            if (UsesDepthPrepass() && Batch.Surface == EMaterialSurface::Cutout)
            {
                RHIGraphicsPipelineDesc DepthDesc = PipelineDesc;
                DepthDesc.bWriteColor = false;
                DepthDesc.bWriteDepth = true;
                DepthDesc.bDepthEqual = false;
                DepthDesc.bDepthLessEqual = false;
                DepthDesc.bAlphaBlend = false;
                Batch.DepthPipeline = Device->CreateGraphicsPipeline(DepthDesc, ErrorMessage);
                if (Batch.DepthPipeline == nullptr)
                {
                    return false;
                }
            }

            const MaterialParameterBlock* Parameter = Instance->FindParameters(GetName());
            const MaterialParameter::TextureBinding Textures = Parameter == nullptr
                ? MaterialParameter::TextureBinding{}
                : MaterialParameter::GetTextureBinding(*Parameter);
            if (!Textures.IsValid())
            {
                SetErrorMessage(ErrorMessage, "Material sampler does not match its textures: " + Mesh.GetPath().generic_string());
                return false;
            }

            for (const auto& [Name, Handle] : Textures.Textures)
            {
                (void)Name;
                if (Handle.IsValid() && UploadTexture(Handle, ErrorMessage) == nullptr)
                {
                    return false;
                }
            }
            if (Textures.Sampler.IsValid() && UploadSampler(Textures.Sampler, ErrorMessage) == nullptr)
            {
                return false;
            }

            if ((UsesDepthPrepass() || bDeferred) && Batch.Surface == EMaterialSurface::Cutout)
            {
                const auto CreateCutoutShadowPipeline = [&](const char* PixelPath) -> std::unique_ptr<RHIPipeline>
                {
                    ShaderCompileInputs Inputs;
                    if (!Shaders.GetCompileInputs(*Shader, Inputs) || Inputs.MaterialPath.empty())
                    {
                        SetErrorMessage(ErrorMessage, "Cutout shadow shader is missing its material: " + Mesh.GetPath().generic_string());
                        return nullptr;
                    }

                    const ShaderHandle ShadowShader = Shaders.Register(
                        Inputs.VertexPath,
                        PixelPath,
                        Inputs.MaterialPath,
                        {},
                        Inputs.DescriptorFields,
                        Inputs.ScalarFields);
                    if (!ShadowShader.IsValid() || !Shaders.LoadShaders(*Device, ShadowShader, ErrorMessage))
                    {
                        return nullptr;
                    }

                    const ShaderReflection* ShadowVertex = Shaders.GetReflection(ShadowShader, ERHIShaderStage::Vertex);
                    const ShaderReflection* ShadowPixel = Shaders.GetReflection(ShadowShader, ERHIShaderStage::Pixel);
                    if (ShadowVertex == nullptr || ShadowPixel == nullptr)
                    {
                        SetErrorMessage(ErrorMessage, "Cutout shadow reflection is missing: " + Mesh.GetPath().generic_string());
                        return nullptr;
                    }

                    const RHIPipelineLayout ShadowLayout = RHIPipelineLayout::FromReflection(*ShadowVertex, *ShadowPixel);
                    RHIGraphicsPipelineDesc ShadowDesc;
                    ShadowDesc.MeshShader = SurfaceMesh;
                    ShadowDesc.PixelShader = Shaders.GetPixelShader(ShadowShader);
                    ShadowDesc.Layout = &ShadowLayout;
                    ShadowDesc.RenderTargetCount = 0;
                    ShadowDesc.Topology = ERHIPrimitiveTopology::TriangleList;
                    ShadowDesc.InputLayout = InputLayout;
                    ShadowDesc.bEnableDepth = true;
                    ShadowDesc.bWriteDepth = true;
                    ShadowDesc.bWriteColor = false;
                    ShadowDesc.DepthFormat = ERHIFormat::D32_Float;
                    ShadowDesc.Cull = PipelineDesc.Cull;
                    ShadowDesc.bFrontCounterClockwise = true;
                    return Device->CreateGraphicsPipeline(ShadowDesc, ErrorMessage);
                };

                Batch.DirectionalShadowPipeline = CreateCutoutShadowPipeline("Depth/CutoutDirectionalShadow.slang");
                if (Batch.DirectionalShadowPipeline == nullptr)
                {
                    return false;
                }

                constexpr uint32 ShadowMaterialBytes = 1024;
                Batch.ShadowMaterial.assign(ShadowMaterialBytes, 0);
                std::map<std::string, std::array<float, 4>> ScalarValues;
                if (Parameter != nullptr)
                {
                    for (const auto& [Name, Scalar] : Parameter->Scalars)
                    {
                        ScalarValues.emplace(Name, Scalar.Value);
                    }
                }

                std::map<std::string, uint32> TextureIndices;
                for (const auto& [Name, Handle] : Textures.Textures)
                {
                    uint32 Descriptor = InvalidShaderDescriptor;
                    if (Handle.IsValid())
                    {
                        const auto Found = TextureDescriptors.find(Handle.Index);
                        if (Found == TextureDescriptors.end())
                        {
                            SetErrorMessage(ErrorMessage, "Cutout shadow texture is missing: " + Mesh.GetPath().generic_string());
                            return false;
                        }

                        Descriptor = Found->second;
                    }

                    TextureIndices.emplace(Name, Descriptor);
                }

                uint32 SamplerDescriptor = InvalidShaderDescriptor;
                if (Textures.Sampler.IsValid())
                {
                    const auto Sampler = GpuSamplers.find(Textures.Sampler.Index);
                    if (Sampler == GpuSamplers.end() || Sampler->second == nullptr)
                    {
                        SetErrorMessage(ErrorMessage, "Cutout shadow sampler is missing: " + Mesh.GetPath().generic_string());
                        return false;
                    }

                    SamplerDescriptor = Sampler->second->GetDescriptorIndex();
                }

                Batch.Layout.WriteScalars(Batch.ShadowMaterial.data(), ScalarValues);
                Batch.Layout.WriteDescriptors(Batch.ShadowMaterial.data(), TextureIndices, SamplerDescriptor);
            }

            MeshBatches.push_back(std::move(Batch));
        }

        return true;
    }

    RHITexture* Renderer::UploadTexture(TextureAssetHandle Handle, std::string* ErrorMessage)
    {
        const TextureAsset* Asset = Assets->ResolveTexture(Handle);
        if (Asset == nullptr)
        {
            SetErrorMessage(ErrorMessage, "Texture handle is invalid");
            return nullptr;
        }

        const auto Found = GpuTextures.find(Handle.Index);
        if (Found != GpuTextures.end())
        {
            return Found->second.get();
        }

        std::vector<RHITextureMipDesc> Mips;
        Mips.reserve(Asset->GetMips().size());
        for (const TextureAsset::Mip& Mip : Asset->GetMips())
        {
            RHITextureMipDesc Desc;
            Desc.Width = Mip.Width;
            Desc.Height = Mip.Height;
            Desc.Pixels = Mip.Pixels.data();
            Desc.Size = static_cast<uint32>(Mip.Pixels.size());
            Mips.push_back(Desc);
        }

        RHITextureDesc TextureDesc;
        if (Asset->GetFormat() == ETextureFormat::RGBA32_Float)
        {
            TextureDesc.Format = ERHIFormat::R32G32B32A32_Float;
        }
        else if (Asset->GetEncoding() == ETextureEncoding::sRGB)
        {
            TextureDesc.Format = ERHIFormat::R8G8B8A8_UNorm_sRGB;
        }
        else
        {
            TextureDesc.Format = ERHIFormat::R8G8B8A8_UNorm;
        }
        TextureDesc.Mips = Mips;
        std::unique_ptr<RHITexture> Texture = Device->CreateTexture(TextureDesc, ErrorMessage);
        if (Texture == nullptr)
        {
            return nullptr;
        }

        RHITexture* Loaded = Texture.get();
        uint32 Created = 0;
        if (!Device->CreateShaderResourceView(*Loaded, Created, ErrorMessage))
        {
            return nullptr;
        }
        TextureDescriptors.emplace(Handle.Index, Created);
        GpuTextures.emplace(Handle.Index, std::move(Texture));
        return Loaded;
    }

    void Renderer::ReleaseUploadedTexture(TextureAssetHandle Handle)
    {
        GpuTextures.erase(Handle.Index);
        TextureDescriptors.erase(Handle.Index);
    }

    RHISampler* Renderer::UploadSampler(SamplerHandle Handle, std::string* ErrorMessage)
    {
        if (!Handle.IsValid())
        {
            SetErrorMessage(ErrorMessage, "Sampler handle is invalid");
            return nullptr;
        }

        const auto Found = GpuSamplers.find(Handle.Index);
        if (Found != GpuSamplers.end())
        {
            return Found->second.get();
        }

        std::unique_ptr<RHISampler> Sampler = Device->CreateSampler(ErrorMessage);
        if (Sampler == nullptr)
        {
            return nullptr;
        }

        RHISampler* Loaded = Sampler.get();
        GpuSamplers.emplace(Handle.Index, std::move(Sampler));
        return Loaded;
    }

    bool Renderer::UploadEnvironment(ShaderManager& Shaders, std::string* ErrorMessage)
    {
        const bool bProcedural =
            ConfigManager::Get().GetGlobalTextureSetting().Source == GlobalTextureSetting::SkySource::Procedural;
        if (!bProcedural)
        {
            const TextureAssetHandle Environment = Assets->GetEnvironmentMap();
            RHITexture* Texture = UploadTexture(Environment, ErrorMessage);
            if (Texture == nullptr)
            {
                return false;
            }

            const auto Descriptor = TextureDescriptors.find(Environment.Index);
            if (Descriptor == TextureDescriptors.end())
            {
                SetErrorMessage(ErrorMessage, "Environment map descriptor is missing");
                return false;
            }

            EnvironmentDescriptor = Descriptor->second;
        }
        else if (!Clouds.Ensure(*Device, ConfigManager::Get().GetGlobalTextureSetting(), ErrorMessage))
        {
            return false;
        }

        RHISampler* Sampler = nullptr;
        const auto ExistingSampler = GpuSamplers.find(0);
        if (ExistingSampler != GpuSamplers.end())
        {
            Sampler = ExistingSampler->second.get();
        }
        else
        {
            std::unique_ptr<RHISampler> Created = Device->CreateSampler(ErrorMessage);
            if (Created == nullptr)
            {
                return false;
            }

            Sampler = Created.get();
            GpuSamplers.emplace(0, std::move(Created));
        }

        EnvironmentSampler = Sampler->GetDescriptorIndex();

        const ShaderHandle SkyShader = Shaders.Register(
            "Sky/SkyVertex.slang",
            "Sky/SkyFragment.slang",
            {},
            {});
        if (!SkyShader.IsValid() || !Shaders.LoadShaders(*Device, SkyShader, ErrorMessage))
        {
            return false;
        }

        const ShaderReflection* SkyVertex = Shaders.GetReflection(SkyShader, ERHIShaderStage::Vertex);
        const ShaderReflection* SkyPixel = Shaders.GetReflection(SkyShader, ERHIShaderStage::Pixel);
        const RHIPipelineLayout SkyLayout = SkyVertex != nullptr && SkyPixel != nullptr
            ? RHIPipelineLayout::FromReflection(*SkyVertex, *SkyPixel)
            : RHIPipelineLayout{};

        RHIGraphicsPipelineDesc PipelineDesc;
        PipelineDesc.VertexShader = Shaders.GetVertexShader(SkyShader);
        PipelineDesc.PixelShader = Shaders.GetPixelShader(SkyShader);
        PipelineDesc.Layout = &SkyLayout;
        PipelineDesc.RenderTargetFormats[0] = GetSceneColorFormat();
        PipelineDesc.Topology = ERHIPrimitiveTopology::TriangleList;
        PipelineDesc.bEnableDepth = false;
        PipelineDesc.DepthFormat = ERHIFormat::D32_Float;
        SkyPipeline = Device->CreateGraphicsPipeline(PipelineDesc, ErrorMessage);
        if (SkyPipeline == nullptr)
        {
            return false;
        }

        SkyConstantBuffer = Device->CreateConstantBuffer(512, ErrorMessage);
        return SkyConstantBuffer != nullptr;
    }

    void Renderer::Finalize()
    {
        CommandList.reset();
        SkyPipeline.reset();
        SkyConstantBuffer.reset();
        EnvironmentDescriptor = 0;
        EnvironmentSampler = 0;
        Clouds.Reset();
        MeshBatches.clear();
        GpuSamplers.clear();
        GpuTextures.clear();
        TextureDescriptors.clear();
        DepthBuffer.reset();
        ConstantBuffer.reset();
        DirectLightBuffer.reset();
        DirectLightBufferIndex = 0xffffffff;
        DirectLightCapacity = 0;
        DirectLightCount = 0;
        DirectLightGpu.clear();
        bDirectLightGpuReady = false;
        ConstantCapacity = 0;
        SwapChain = nullptr;
        ShaderLibrary = nullptr;
        Device = nullptr;
    }

    void Renderer::SetCameraMoveSpeed(
        float ForwardSpeed,
        float RightSpeed,
        float UpSpeed,
        float DownSpeed)
    {
        ViewCamera.SetMoveSpeed(ForwardSpeed, RightSpeed, UpSpeed, DownSpeed);
    }

    void Renderer::UpdateCamera(
        float DeltaTime,
        float Forward,
        float Right,
        float Up,
        float Yaw,
        float Pitch)
    {
        FrameDeltaTime = DeltaTime;
        ViewCamera.AddLook(Yaw, Pitch);
        ViewCamera.Move(DeltaTime, Forward, Right, Up);
    }

    void Renderer::Sync(const Scene& InScene)
    {
        SyncRenderProxy(InScene, SceneProxy);
    }
}
