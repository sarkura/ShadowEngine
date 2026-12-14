#pragma once

#include "Framework/Common/Public/NonCopyable.h"
#include "Framework/Config/Public/ConfigSetting.h"
#include "Framework/UI/Public/UIManager.h"
#include "Framework/Render/Public/Camera.h"
#include "Framework/Render/Public/CloudField.h"
#include "Framework/Render/Public/InstanceScene.h"
#include "Framework/Render/Public/MeshBatch.h"
#include "Framework/Render/Public/RenderProxy.h"
#include "Framework/Render/Public/RenderQueue.h"
#include "Framework/Render/Public/UIRender.h"
#include "Framework/RHI/Public/RHIBuffer.h"
#include "Framework/RHI/Public/RHICommandList.h"
#include "Framework/RHI/Public/RHIPipeline.h"
#include "Framework/RHI/Public/RHISampler.h"
#include "Framework/RHI/Public/RHIShader.h"
#include "Framework/RHI/Public/RHITexture.h"
#include "Framework/RHI/Public/RHITypes.h"

#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace ShadowEngine
{
    class AssetManager;
    class RenderPass;
    class RHIDevice;
    class RHISwapChain;
    class Scene;
    class ShaderManager;

    struct RenderPassContext;

    class Renderer : public NonCopyable
    {
        public:
            Renderer() = default;
            virtual ~Renderer();

            bool Initialize(
                RHIDevice& InDevice,
                RHISwapChain& InSwapChain,
                ShaderManager& Shaders,
                AssetManager& InAssets,
                const Scene& InScene,
                const RHIColor& InClearColor,
                std::string* ErrorMessage = nullptr);
            void Finalize();

            void Sync(const Scene& InScene);
            virtual bool RenderFrame();
            bool Resize(uint32 Width, uint32 Height, std::string* ErrorMessage = nullptr);
            void UpdateCamera(float DeltaTime, float Forward, float Right, float Up, float Yaw, float Pitch);
            void SetCameraMoveSpeed(float ForwardSpeed, float RightSpeed, float UpSpeed, float DownSpeed);

        protected:
            [[nodiscard]] virtual const char* GetName() const = 0;

            static constexpr uint32 ConstantAlignment = 1024;

            [[nodiscard]] virtual bool DrawsSkyBackground() const
            {
                return false;
            }

            [[nodiscard]] virtual bool UsesDepthPrepass() const
            {
                return false;
            }

            [[nodiscard]] virtual bool UsesGBuffer() const
            {
                return false;
            }

            [[nodiscard]] virtual ERHIFormat GetSceneColorFormat() const;

            virtual bool PrepareFrame();
            virtual void PopulateContext(RenderPassContext& Context);
            virtual void StoreFrameHistory();

            std::vector<GpuDirectLight> DirectLightGpu;
            bool bDirectLightGpuReady = false;

            bool CollectVisibleItems(const RenderItemFilter& Filter, RenderQueue& Queue);
            void SelectVisiblePointLights(uint32 Limit, std::vector<PointLightRenderProxy>& Out) const;
            void SelectVisibleAreaLights(uint32 Limit, std::vector<AreaLightRenderProxy>& Out) const;
            void ReleaseUploadedTexture(TextureAssetHandle Handle);

            RHIDevice* Device = nullptr;
            RHISwapChain* SwapChain = nullptr;
            AssetManager* Assets = nullptr;
            ShaderManager* ShaderLibrary = nullptr;
            RHIColor ClearColor;

            std::unique_ptr<RHICommandList> CommandList;
            std::unique_ptr<RHIBuffer> ConstantBuffer;
            std::unique_ptr<RHIBuffer> DirectLightBuffer;
            uint32 DirectLightBufferIndex = 0xffffffff;
            uint32 DirectLightCapacity = 0;
            uint32 DirectLightCount = 0;
            std::unique_ptr<RHIPipeline> SkyPipeline;
            std::unique_ptr<RHIBuffer> SkyConstantBuffer;
            std::unique_ptr<RHITexture> SkyTrace;
            uint32 SkyTraceDescriptor = 0xffffffff;
            uint32 SkyTraceWidth = 0;
            uint32 SkyTraceHeight = 0;
            uint32 EnvironmentDescriptor = 0;
            uint32 EnvironmentSampler = 0;
            CloudField Clouds;
            std::unique_ptr<RHITexture> DepthBuffer;
            std::unordered_map<uint32, std::unique_ptr<RHISampler>> GpuSamplers;
            std::unordered_map<uint32, uint32> TextureDescriptors;
            std::vector<MeshBatch> MeshBatches;
            RenderProxy SceneProxy;
            uint32 ConstantCapacity = 0;
            Camera ViewCamera;
            float FrameDeltaTime = 0.0F;
            UIManager::State FrameInterface;
            GlobalTextureSetting::Setting FrameSky;
            bool bInterfaceActive = false;
            RenderPass* FramePass = nullptr;
            UIRender Interface;

        private:
            RenderItemFilter ItemFilter;
            RenderQueue DrawQueue;
            InstanceScene Instances;

            struct ViewFrustum
            {
                float Planes[6][4] = {};
                bool bValid = false;
            };

            ViewFrustum FrameFrustum;

            bool UploadDirectLights();
            bool UploadMesh(ShaderManager& Shaders, MeshHandle Mesh, std::string* ErrorMessage);
            bool UploadEnvironment(ShaderManager& Shaders, std::string* ErrorMessage);
            bool EnsureSkyTrace(uint32 Width, uint32 Height, std::string* ErrorMessage);
            RHITexture* UploadTexture(TextureAssetHandle Texture, std::string* ErrorMessage);
            RHISampler* UploadSampler(SamplerHandle Sampler, std::string* ErrorMessage);

            std::unordered_map<uint32, std::unique_ptr<RHITexture>> GpuTextures;
    };
}
