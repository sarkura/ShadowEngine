#include "Framework/Render/Public/InstanceScene.h"

#include "ThirdPartyAdapter/Mathematics/Public/GLMAdapter.h"
#include "Framework/Asset/Public/AssetManager.h"
#include "Framework/Asset/Public/MeshAsset.h"
#include "Framework/Common/Public/Log.h"
#include "Framework/RHI/Public/RHIDevice.h"
#include "Framework/Shader/Public/ShaderManager.h"

#include <algorithm>
#include <cstring>
#include <limits>

namespace ShadowEngine
{
    namespace
    {
        void WorldBounds(const float World[16], const float LocalMin[3], const float LocalMax[3], float OutMin[3], float OutMax[3])
        {
            const Mat4 Matrix = GLMAdapter::MakeMat4(World);
            OutMin[0] = std::numeric_limits<float>::max();
            OutMin[1] = OutMin[0];
            OutMin[2] = OutMin[0];
            OutMax[0] = std::numeric_limits<float>::lowest();
            OutMax[1] = OutMax[0];
            OutMax[2] = OutMax[0];
            for (int Corner = 0; Corner < 8; ++Corner)
            {
                const Vec3 Local(
                    (Corner & 1) != 0 ? LocalMax[0] : LocalMin[0],
                    (Corner & 2) != 0 ? LocalMax[1] : LocalMin[1],
                    (Corner & 4) != 0 ? LocalMax[2] : LocalMin[2]);
                const Vec3 Point = Vec3(Matrix * Vec4(Local, 1.0F));
                OutMin[0] = std::min(OutMin[0], Point.x);
                OutMin[1] = std::min(OutMin[1], Point.y);
                OutMin[2] = std::min(OutMin[2], Point.z);
                OutMax[0] = std::max(OutMax[0], Point.x);
                OutMax[1] = std::max(OutMax[1], Point.y);
                OutMax[2] = std::max(OutMax[2], Point.z);
            }
        }

        uint32 DispatchCount(uint32 Count)
        {
            return std::max((Count + 63u) / 64u, 1u);
        }
    }

    bool InstanceScene::Ensure(RHIDevice& InDevice, ShaderManager& Shaders, std::string* ErrorMessage)
    {
        static_assert(sizeof(GpuSceneInstance) == 224);
        static_assert(sizeof(GpuInstanceRange) == 16);
        static_assert(sizeof(GpuCullConstants) == 128);
        static_assert(sizeof(GpuCullConstants) <= CullConstantStride);
        static_assert(sizeof(RHIDispatchMeshArguments) == 12);
        if (ArgsPipeline != nullptr && ConstantBuffer != nullptr)
        {
            return true;
        }

        Device = &InDevice;
        RHIShader* ClearShader = Shaders.LoadStandalone(InDevice, "Mesh/InstanceCull.slang", "ClearMain", ERHIShaderStage::Compute, ErrorMessage);
        RHIShader* CullShader = Shaders.LoadStandalone(InDevice, "Mesh/InstanceCull.slang", "CullMain", ERHIShaderStage::Compute, ErrorMessage);
        RHIShader* ArgsShader = Shaders.LoadStandalone(InDevice, "Mesh/InstanceCull.slang", "ArgsMain", ERHIShaderStage::Compute, ErrorMessage);
        if (ClearShader == nullptr || CullShader == nullptr || ArgsShader == nullptr)
        {
            return false;
        }
        ClearPipeline = InDevice.CreateComputePipeline(*ClearShader, ErrorMessage);
        CullPipeline = InDevice.CreateComputePipeline(*CullShader, ErrorMessage);
        ArgsPipeline = InDevice.CreateComputePipeline(*ArgsShader, ErrorMessage);
        if (ClearPipeline == nullptr || CullPipeline == nullptr || ArgsPipeline == nullptr)
        {
            return false;
        }

        ConstantBuffer = InDevice.CreateConstantBuffer(CullConstantSlots * CullConstantStride, ErrorMessage);
        return ConstantBuffer != nullptr && EnsureCapacity(1, 1, ErrorMessage);
    }

    void InstanceScene::Reset()
    {
        SceneBuffer.reset();
        RangeBuffer.reset();
        VisibleBuffer.reset();
        CounterBuffer.reset();
        ArgumentBuffer.reset();
        ConstantBuffer.reset();
        ClearPipeline.reset();
        CullPipeline.reset();
        ArgsPipeline.reset();
        SceneDescriptor = 0xffffffff;
        RangeDescriptor = 0xffffffff;
        VisibleDescriptor = 0xffffffff;
        CounterDescriptor = 0xffffffff;
        ArgumentDescriptor = 0xffffffff;
        SceneCapacity = 0;
        GroupCapacity = 0;
        Groups.clear();
        Device = nullptr;
    }

    bool InstanceScene::EnsureCapacity(uint32 InstanceCount, uint32 GroupCount, std::string* ErrorMessage)
    {
        if (Device == nullptr)
        {
            return false;
        }

        const uint32 Instances = std::max(InstanceCount, 1u);
        const uint32 GroupElements = std::max(GroupCount, 1u);
        if (SceneBuffer == nullptr || SceneCapacity < Instances)
        {
            std::unique_ptr<RHIBuffer> Next = Device->CreateStructuredBuffer(Instances, InstanceStride, ErrorMessage);
            if (Next == nullptr)
            {
                return false;
            }
            if (SceneDescriptor == 0xffffffff)
            {
                if (!Device->CreateBufferShaderResourceView(*Next, Instances, InstanceStride, SceneDescriptor, ErrorMessage))
                {
                    return false;
                }
            }
            else if (!Device->UpdateBufferShaderResourceView(*Next, Instances, InstanceStride, SceneDescriptor, ErrorMessage))
            {
                return false;
            }

            std::unique_ptr<RHIBuffer> Visible = Device->CreateStorageBuffer(Instances * InstanceStride, InstanceStride, ErrorMessage);
            if (Visible == nullptr)
            {
                return false;
            }
            if (VisibleDescriptor == 0xffffffff)
            {
                if (!Device->CreateBufferUnorderedAccessView(*Visible, Instances, InstanceStride, false, VisibleDescriptor, ErrorMessage))
                {
                    return false;
                }
            }
            else if (!Device->UpdateBufferUnorderedAccessView(*Visible, Instances, InstanceStride, false, VisibleDescriptor, ErrorMessage))
            {
                return false;
            }

            SceneBuffer = std::move(Next);
            VisibleBuffer = std::move(Visible);
            SceneCapacity = Instances;
        }

        if (RangeBuffer == nullptr || CounterBuffer == nullptr || ArgumentBuffer == nullptr || GroupCapacity < GroupElements)
        {
            std::unique_ptr<RHIBuffer> Ranges = Device->CreateStructuredBuffer(GroupElements, sizeof(GpuInstanceRange), ErrorMessage);
            if (Ranges == nullptr)
            {
                return false;
            }
            if (RangeDescriptor == 0xffffffff)
            {
                if (!Device->CreateBufferShaderResourceView(*Ranges, GroupElements, sizeof(GpuInstanceRange), RangeDescriptor, ErrorMessage))
                {
                    return false;
                }
            }
            else if (!Device->UpdateBufferShaderResourceView(
                         *Ranges,
                         GroupElements,
                         sizeof(GpuInstanceRange),
                         RangeDescriptor,
                         ErrorMessage))
            {
                return false;
            }

            std::unique_ptr<RHIBuffer> Counters = Device->CreateStorageBuffer(GroupElements * sizeof(uint32), sizeof(uint32), ErrorMessage);
            if (Counters == nullptr)
            {
                return false;
            }
            if (CounterDescriptor == 0xffffffff)
            {
                if (!Device->CreateBufferUnorderedAccessView(*Counters, GroupElements, sizeof(uint32), false, CounterDescriptor, ErrorMessage))
                {
                    return false;
                }
            }
            else if (!Device->UpdateBufferUnorderedAccessView(*Counters, GroupElements, sizeof(uint32), false, CounterDescriptor, ErrorMessage))
            {
                return false;
            }

            const uint32 ArgumentBytes = GroupElements * sizeof(RHIDispatchMeshArguments);
            std::unique_ptr<RHIBuffer> Arguments = Device->CreateStorageBuffer(ArgumentBytes, 0, ErrorMessage);
            if (Arguments == nullptr)
            {
                return false;
            }
            if (ArgumentDescriptor == 0xffffffff)
            {
                if (!Device->CreateBufferUnorderedAccessView(*Arguments, ArgumentBytes / 4u, 0, true, ArgumentDescriptor, ErrorMessage))
                {
                    return false;
                }
            }
            else if (!Device->UpdateBufferUnorderedAccessView(*Arguments, ArgumentBytes / 4u, 0, true, ArgumentDescriptor, ErrorMessage))
            {
                return false;
            }

            RangeBuffer = std::move(Ranges);
            CounterBuffer = std::move(Counters);
            ArgumentBuffer = std::move(Arguments);
            GroupCapacity = GroupElements;
        }

        return true;
    }

    bool InstanceScene::Build(
        const std::vector<RenderItem>& Items,
        const std::vector<MeshBatch>& Batches,
        const AssetManager& Assets,
        const std::vector<float>* PreviousWorlds,
        std::string* ErrorMessage)
    {
        Groups.clear();
        if (Device == nullptr)
        {
            Log::Error("Instance scene is not ready");
            return false;
        }

        struct Key
        {
            uint32 Mesh = 0;
            uint32 Section = 0;
            uint32 Material = 0;
            uint32 Item = 0;
        };
        std::vector<Key> Order;
        Order.reserve(Items.size());
        for (uint32 Index = 0; Index < static_cast<uint32>(Items.size()); ++Index)
        {
            Key Entry;
            Entry.Mesh = Items[Index].Mesh.Index;
            Entry.Section = Items[Index].Section;
            Entry.Material = Items[Index].Material.Index;
            Entry.Item = Index;
            Order.push_back(Entry);
        }
        std::stable_sort(Order.begin(), Order.end(), [](const Key& Left, const Key& Right)
        {
            if (Left.Mesh != Right.Mesh)
            {
                return Left.Mesh < Right.Mesh;
            }
            if (Left.Section != Right.Section)
            {
                return Left.Section < Right.Section;
            }
            if (Left.Material != Right.Material)
            {
                return Left.Material < Right.Material;
            }
            return Left.Item < Right.Item;
        });

        std::vector<GpuSceneInstance> Instances;
        std::vector<GpuInstanceRange> Ranges;
        Instances.reserve(Order.size());
        for (uint32 Index = 0; Index < static_cast<uint32>(Order.size()); ++Index)
        {
            const RenderItem& Item = Items[Order[Index].Item];
            const bool bNew = Groups.empty() ||
                Groups.back().Batch == nullptr ||
                Groups.back().SourceItem >= Items.size() ||
                Items[Groups.back().SourceItem].Mesh.Index != Item.Mesh.Index ||
                Items[Groups.back().SourceItem].Section != Item.Section ||
                Items[Groups.back().SourceItem].Material.Index != Item.Material.Index;
            if (bNew)
            {
                const MeshBatch* Batch = FindMeshBatch(Batches, Item.Mesh, Item.Section);
                const MeshAsset* Mesh = Assets.ResolveMesh(Item.Mesh);
                if (Batch == nullptr || Mesh == nullptr || Item.Section >= Mesh->GetSections().size())
                {
                    Log::Error("Instance group is missing a mesh");
                    return false;
                }

                InstanceGroup Group;
                Group.Batch = Batch;
                Group.First = static_cast<uint32>(Instances.size());
                Group.ConstantSlot = static_cast<uint32>(Groups.size());
                Group.SourceItem = Order[Index].Item;
                Group.Surface = Batch->Surface;
                Group.bTwoSided = Batch->bTwoSided;
                Group.Origin[0] = Item.World[12];
                Group.Origin[1] = Item.World[13];
                Group.Origin[2] = Item.World[14];
                Groups.push_back(Group);
                Ranges.push_back({});
                Ranges.back().First = Group.First;
                Ranges.back().MeshletCount = Batch->MeshletCount;
            }

            const MeshAsset* Mesh = Assets.ResolveMesh(Item.Mesh);
            const MeshSection& Section = Mesh->GetSections()[Item.Section];
            GpuSceneInstance Record{};
            std::memcpy(Record.World, Item.World, sizeof(Record.World));
            std::memcpy(Record.NormalMatrix, Item.NormalMatrix, sizeof(Record.NormalMatrix));
            const size_t PreviousIndex = static_cast<size_t>(Item.ProxyIndex) * 16;
            if (PreviousWorlds != nullptr && PreviousIndex + 16 <= PreviousWorlds->size())
            {
                std::memcpy(Record.PreviousWorld, PreviousWorlds->data() + PreviousIndex, sizeof(Record.PreviousWorld));
            }
            else
            {
                std::memcpy(Record.PreviousWorld, Record.World, sizeof(Record.PreviousWorld));
            }
            WorldBounds(Item.World, Section.BoundsMin, Section.BoundsMax, Record.BoundsMin, Record.BoundsMax);
            const uint32 GroupIndex = static_cast<uint32>(Groups.size() - 1);
            std::memcpy(&Record.BoundsMax[3], &GroupIndex, sizeof(uint32));
            Instances.push_back(Record);
            ++Groups.back().Count;
            Ranges.back().Count = Groups.back().Count;
        }

        if (!EnsureCapacity(static_cast<uint32>(std::max<size_t>(Instances.size(), 1)), static_cast<uint32>(std::max<size_t>(Ranges.size(), 1)), ErrorMessage))
        {
            return false;
        }

        if (!Instances.empty() && !SceneBuffer->Update(0, {reinterpret_cast<const uint8*>(Instances.data()), static_cast<uint32>(Instances.size() * sizeof(GpuSceneInstance))}))
        {
            Log::Error("Failed to upload scene instances");
            return false;
        }
        if (!Ranges.empty() && !RangeBuffer->Update(0, {reinterpret_cast<const uint8*>(Ranges.data()), static_cast<uint32>(Ranges.size() * sizeof(GpuInstanceRange))}))
        {
            Log::Error("Failed to upload instance groups");
            return false;
        }
        return true;
    }

    void InstanceScene::BuildPlanes(const float ViewProjection[16], float Planes[6][4])
    {
        const auto Row = [&](uint32 RowIndex) -> Vec4
        {
            return Vec4(
                ViewProjection[RowIndex],
                ViewProjection[4 + RowIndex],
                ViewProjection[8 + RowIndex],
                ViewProjection[12 + RowIndex]);
        };
        const Vec4 Row0 = Row(0);
        const Vec4 Row1 = Row(1);
        const Vec4 Row2 = Row(2);
        const Vec4 Row3 = Row(3);
        const Vec4 Raw[6] = {Row3 + Row0, Row3 - Row0, Row3 + Row1, Row3 - Row1, Row2, Row3 - Row2};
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

    bool InstanceScene::Cull(
        RHICommandList& Commands,
        const float Planes[6][4],
        uint32 ConstantSlot,
        std::string* ErrorMessage)
    {
        (void)ErrorMessage;
        if (Groups.empty())
        {
            return true;
        }
        if (ConstantSlot >= CullConstantSlots || ConstantBuffer == nullptr || ClearPipeline == nullptr || CullPipeline == nullptr || ArgsPipeline == nullptr)
        {
            Log::Error("Instance cull constants are full");
            return false;
        }

        GpuCullConstants Constants{};
        std::memcpy(Constants.Planes, Planes, sizeof(Constants.Planes));
        Constants.SceneBuffer = SceneDescriptor;
        Constants.RangeBuffer = RangeDescriptor;
        Constants.VisibleBuffer = VisibleDescriptor;
        Constants.CounterBuffer = CounterDescriptor;
        Constants.ArgumentBuffer = ArgumentDescriptor;
        Constants.InstanceCount = 0;
        Constants.GroupCount = static_cast<uint32>(Groups.size());
        for (const InstanceGroup& Group : Groups)
        {
            Constants.InstanceCount += Group.Count;
        }
        if (!ConstantBuffer->Update(ConstantSlot * CullConstantStride, {reinterpret_cast<const uint8*>(&Constants), sizeof(Constants)}))
        {
            Log::Error("Failed to write instance cull constants");
            return false;
        }

        Commands.UseBufferAsUnorderedAccess(*VisibleBuffer);
        Commands.UseBufferAsUnorderedAccess(*CounterBuffer);
        Commands.UseBufferAsUnorderedAccess(*ArgumentBuffer);
        Commands.BarrierUnorderedAccess(*VisibleBuffer);
        const auto DispatchPass = [&](RHIPipeline& Pipeline, uint32 Count)
        {
            Commands.SetPipeline(Pipeline);
            Commands.BindShaderResources();
            Commands.SetConstantBuffer(*ConstantBuffer, ConstantSlot * CullConstantStride);
            Commands.Dispatch(DispatchCount(Count), 1, 1);
        };
        DispatchPass(*ClearPipeline, Constants.GroupCount);
        Commands.BarrierUnorderedAccess(*CounterBuffer);
        DispatchPass(*CullPipeline, Constants.InstanceCount);
        Commands.BarrierUnorderedAccess(*VisibleBuffer);
        Commands.BarrierUnorderedAccess(*CounterBuffer);
        DispatchPass(*ArgsPipeline, Constants.GroupCount);
        Commands.BarrierUnorderedAccess(*ArgumentBuffer);
        Commands.UseBufferAsShaderResource(*VisibleBuffer);
        Commands.UseBufferAsIndirectArgument(*ArgumentBuffer);
        return true;
    }

    void InstanceScene::Draw(
        RHICommandList& Commands,
        uint32 GroupIndex,
        RHIPipeline& Pipeline,
        RHIBuffer& Constants,
        uint32 ConstantOffset) const
    {
        if (GroupIndex >= Groups.size() || Groups[GroupIndex].Batch == nullptr || VisibleBuffer == nullptr || ArgumentBuffer == nullptr)
        {
            return;
        }

        const InstanceGroup& Group = Groups[GroupIndex];
        DrawMeshBatch(
            Commands,
            *Group.Batch,
            Pipeline,
            Constants,
            ConstantOffset,
            *VisibleBuffer,
            Group.First * InstanceStride,
            *ArgumentBuffer,
            GroupIndex * static_cast<uint32>(sizeof(RHIDispatchMeshArguments)));
    }
}
