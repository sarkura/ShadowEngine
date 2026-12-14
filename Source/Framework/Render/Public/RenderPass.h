#pragma once

#include "Framework/Common/Public/NonCopyable.h"
#include "Framework/Config/Public/ConfigSetting.h"
#include "Framework/UI/Public/UIManager.h"
#include "Framework/Render/Public/Camera.h"
#include "Framework/Render/Public/CloudBinding.h"
#include "Framework/Render/Public/ShadowTechnique.h"
#include "Framework/Render/Public/MeshBatch.h"
#include "Framework/Render/Public/RenderQueue.h"
#include "Framework/RHI/Public/RHISampler.h"
#include "Framework/RHI/Public/RHITypes.h"

#include <memory>
#include <unordered_map>
#include <vector>

namespace ShadowEngine
{
    class AssetManager;
    class RHIBuffer;
    class RHICommandList;
    class RHIDevice;
    class RHIPipeline;
    class RHISwapChain;
    class RHITexture;
    class ShaderManager;

    struct RenderPassContext
    {
        RHIDevice* Device = nullptr;
        RHISwapChain* SwapChain = nullptr;
        RHICommandList* CommandList = nullptr;
        RHIBuffer* ConstantBuffer = nullptr;
        RHITexture* DepthBuffer = nullptr;
        AssetManager* Assets = nullptr;
        ShaderManager* Shaders = nullptr;
        const Camera* View = nullptr;
        const std::vector<MeshBatch>* Batches = nullptr;
        const std::unordered_map<uint32, uint32>* TextureDescriptors = nullptr;
        const std::unordered_map<uint32, std::unique_ptr<RHISampler>>* Samplers = nullptr;
        const std::vector<DirectLightRenderProxy>* DirectLights = nullptr;
        uint32 DirectLightBuffer = 0xffffffff;
        uint32 DirectLightCount = 0;
        const std::vector<PointLightRenderProxy>* PointLights = nullptr;
        const std::vector<AreaLightRenderProxy>* AreaLights = nullptr;
        const SkyLightRenderProxy* SkyLight = nullptr;
        RHIPipeline* SkyPipeline = nullptr;
        RHIPipeline* DepthPrepassPipeline = nullptr;
        RHIPipeline* DepthPrepassTwoSidedPipeline = nullptr;
        RHIBuffer* SkyConstants = nullptr;
        const struct ImageBasedLightBinding* ImageBasedLight = nullptr;
        const ForwardShadowBinding* Shadow = nullptr;
        ShadowTechnique* Shadows = nullptr;
        const std::vector<MeshRenderProxy>* ShadowCasters = nullptr;
        uint32 EnvironmentDescriptor = 0;
        uint32 EnvironmentSampler = 0;
        RHITexture* SkyTrace = nullptr;
        uint32 SkyTraceDescriptor = 0xffffffff;
        CloudGpuBinding CloudBinding;
        RHITexture* SceneColor = nullptr;
        RHITexture* GBufferA = nullptr;
        RHITexture* GBufferB = nullptr;
        RHITexture* GBufferC = nullptr;
        RHIPipeline* DeferredLightPipeline = nullptr;
        RHIBuffer* DeferredLightConstants = nullptr;
        uint32 GBufferADescriptor = 0xffffffff;
        uint32 GBufferBDescriptor = 0xffffffff;
        uint32 GBufferCDescriptor = 0xffffffff;
        uint32 GBufferDepthDescriptor = 0xffffffff;
        uint32 GBufferSampler = 0xffffffff;
        class InstanceScene* Instances = nullptr;
        class PostProcess* Post = nullptr;
        class UIRender* Interface = nullptr;
        float FrameDeltaTime = 0.0F;
        UIManager::State InterfaceState;
        GlobalTextureSetting::Setting Sky;
        bool bInterfaceActive = false;
        float ProjectionJitterX = 0.0F;
        float ProjectionJitterY = 0.0F;
        const float* PreviousViewProjection = nullptr;
        const std::vector<float>* PreviousWorlds = nullptr;
        float* StoredViewProjection = nullptr;
        RHIColor ClearColor;
        uint32 ConstantCapacity = 0;
        uint32 ConstantAlignment = 1024;
    };

    class RenderPass : public NonCopyable
    {
        public:
            RenderPass() = default;
            virtual ~RenderPass() = default;

            virtual bool Execute(const RenderQueue& Queue, const RenderPassContext& Context) = 0;
    };
}
