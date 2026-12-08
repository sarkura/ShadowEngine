#pragma once

#include "Framework/Common/Public/NonCopyable.h"
#include "Framework/Material/Public/MaterialHandle.h"
#include "Framework/Render/Public/MeshBatch.h"
#include "Framework/Render/Public/RenderItem.h"

#include <string>
#include <vector>

namespace ShadowEngine
{
    class AssetManager;
    class RHIDevice;
    class ShaderManager;

    struct InstanceGroup
    {
        const MeshBatch* Batch = nullptr;
        uint32 First = 0;
        uint32 Count = 0;
        uint32 ConstantSlot = 0;
        uint32 SourceItem = 0;
        EMaterialSurface Surface = EMaterialSurface::Opaque;
        bool bTwoSided = false;
        float Origin[3] = {};
    };

    class InstanceScene final : public NonCopyable
    {
        public:
            bool Ensure(RHIDevice& Device, ShaderManager& Shaders, std::string* ErrorMessage);
            void Reset();

            bool Build(
                const std::vector<RenderItem>& Items,
                const std::vector<MeshBatch>& Batches,
                const AssetManager& Assets,
                const std::vector<float>* PreviousWorlds,
                std::string* ErrorMessage);

            bool Cull(
                RHICommandList& Commands,
                const float Planes[6][4],
                uint32 ConstantSlot,
                std::string* ErrorMessage);

            void Draw(
                RHICommandList& Commands,
                uint32 GroupIndex,
                RHIPipeline& Pipeline,
                RHIBuffer& Constants,
                uint32 ConstantOffset) const;

            [[nodiscard]] const std::vector<InstanceGroup>& GetGroups() const
            {
                return Groups;
            }

            static void BuildPlanes(const float ViewProjection[16], float Planes[6][4]);

        private:
            struct GpuSceneInstance
            {
                float World[16] = {};
                float PreviousWorld[16] = {};
                float NormalMatrix[16] = {};
                float BoundsMin[4] = {};
                float BoundsMax[4] = {};
            };

            struct GpuInstanceRange
            {
                uint32 First = 0;
                uint32 Count = 0;
                uint32 MeshletCount = 0;
                uint32 Pad = 0;
            };

            struct GpuCullConstants
            {
                float Planes[6][4] = {};
                uint32 SceneBuffer = 0;
                uint32 RangeBuffer = 0;
                uint32 VisibleBuffer = 0;
                uint32 CounterBuffer = 0;
                uint32 ArgumentBuffer = 0;
                uint32 InstanceCount = 0;
                uint32 GroupCount = 0;
                uint32 Pad = 0;
            };

            bool EnsureCapacity(uint32 InstanceCount, uint32 GroupCount, std::string* ErrorMessage);

            static constexpr uint32 CullConstantSlots = 4096;
            static constexpr uint32 CullConstantStride = 256;
            static constexpr uint32 InstanceStride = sizeof(GpuSceneInstance);

            RHIDevice* Device = nullptr;
            std::unique_ptr<RHIBuffer> SceneBuffer;
            std::unique_ptr<RHIBuffer> RangeBuffer;
            std::unique_ptr<RHIBuffer> VisibleBuffer;
            std::unique_ptr<RHIBuffer> CounterBuffer;
            std::unique_ptr<RHIBuffer> ArgumentBuffer;
            std::unique_ptr<RHIBuffer> ConstantBuffer;
            std::unique_ptr<RHIPipeline> ClearPipeline;
            std::unique_ptr<RHIPipeline> CullPipeline;
            std::unique_ptr<RHIPipeline> ArgsPipeline;
            uint32 SceneDescriptor = 0xffffffff;
            uint32 RangeDescriptor = 0xffffffff;
            uint32 VisibleDescriptor = 0xffffffff;
            uint32 CounterDescriptor = 0xffffffff;
            uint32 ArgumentDescriptor = 0xffffffff;
            uint32 SceneCapacity = 0;
            uint32 GroupCapacity = 0;
            std::vector<InstanceGroup> Groups;
    };
}
