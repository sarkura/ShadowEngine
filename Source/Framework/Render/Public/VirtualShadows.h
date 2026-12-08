#pragma once

#include "Framework/Render/Public/ShadowTechnique.h"
#include "Framework/RHI/Public/RHIEnums.h"

#include <memory>
#include <string>
#include <vector>

namespace ShadowEngine
{
    class RHIBuffer;
    class RHIPipeline;
    class RHISampler;
    class RHITexture;

    class VirtualShadows final : public ShadowTechnique
    {
        public:
            VirtualShadows();
            ~VirtualShadows() override;

            bool Ensure(RHIDevice& Device, ShaderManager& Shaders, std::string* ErrorMessage) override;

            bool Prepare(
                const std::vector<MeshBatch>& Batches,
                const std::vector<MeshRenderProxy>& Casters,
                const AssetManager& Assets,
                const Camera& View,
                const std::vector<DirectLightRenderProxy>& DirectLights,
                const std::vector<PointLightRenderProxy>& PointLights,
                const std::vector<AreaLightRenderProxy>& AreaLights,
                float ShadowNormalBias,
                std::string* ErrorMessage) override;

            bool Record(
                RHICommandList& Commands,
                const std::vector<MeshBatch>& Batches,
                const std::vector<MeshRenderProxy>& Casters,
                InstanceScene& Instances) override;

            [[nodiscard]] const ForwardShadowBinding& GetBinding() const override
            {
                return Binding;
            }

            [[nodiscard]] const std::vector<GpuDirectLight>& GetDirectLights() const override
            {
                return PreparedLights;
            }

            struct WorldCaster
            {
                const MeshBatch* Batch = nullptr;
                float World[16] = {};
                float NormalMatrix[16] = {};
                float Min[3] = {};
                float Max[3] = {};
                bool bTwoSided = false;
            };

        private:
            struct ClipLevel
            {
                float MinX = 0.0F;
                float MinY = 0.0F;
                float Size = 0.0F;
                float Near = 0.05F;
                float Far = 1.0F;
                float Clip[16] = {};
                bool bActive = false;
            };

            struct VirtualPage
            {
                uint32 Level = 0;
                uint32 X = 0;
                uint32 Y = 0;
                uint32 Physical = 0;
                float MinX = 0.0F;
                float MinY = 0.0F;
                float MaxX = 0.0F;
                float MaxY = 0.0F;
                float DrawClip[16] = {};
            };

            struct CasterBound
            {
                const MeshBatch* Batch = nullptr;
                float World[16] = {};
                float NormalMatrix[16] = {};
                float MinX = 0.0F;
                float MinY = 0.0F;
                float MaxX = 0.0F;
                float MaxY = 0.0F;
                bool bTwoSided = false;
            };

            struct DirectionalSet
            {
                float LightView[16] = {};
                ClipLevel Levels[4];
                std::vector<CasterBound> Bounds;
                uint32 LightIndex = 0;
            };

            std::unique_ptr<RHIPipeline> CreateDepthPipeline(
                RHIDevice& Device,
                ShaderManager& Shaders,
                const char* ShaderPath,
                const char* MeshShaderPath,
                ERHICullMode Cull,
                std::string* ErrorMessage);

            bool EnsurePageTable(uint32 LevelCount, std::string* ErrorMessage);
            bool EnsureAtlas(uint32 PageCount, std::string* ErrorMessage);

            std::unique_ptr<RHITexture> Atlas;
            std::unique_ptr<RHITexture> PageTable;
            std::unique_ptr<RHIPipeline> DirectionalPipeline;
            std::unique_ptr<RHIPipeline> DirectionalTwoSidedPipeline;
            std::unique_ptr<RHIBuffer> ConstantBuffer;
            std::unique_ptr<RHISampler> PageSampler;
            ForwardShadowBinding Binding;
            std::vector<GpuDirectLight> PreparedLights;
            std::vector<DirectionalSet> DirectionalSets;
            std::vector<VirtualPage> Pages;
            std::vector<WorldCaster> WorldCasters;
            std::vector<uint8> PagePixels;
            PointLightRenderProxy ActivePoints[4];
            AreaLightRenderProxy ActiveAreas[2];
            uint32 AtlasDescriptor = InvalidShaderDescriptor;
            uint32 PageDescriptor = InvalidShaderDescriptor;
            uint32 PageSamplerDescriptor = InvalidShaderDescriptor;
            uint32 PageTableHeight = 0;
            uint32 PhysicalPagesY = 16;
            uint32 PhysicalPageCapacity = 256;
            uint32 ConstantCapacity = 4096;
            uint32 DirectionalLevelCount = 0;
            uint32 AreaLevelBase = 0;
            std::string ShadowPageWarning;
            RHIDevice* ShadowDevice = nullptr;
            bool bDirectActive = false;
            bool bReady = false;
    };
}
