#pragma once

#include "Framework/Common/Public/NonCopyable.h"
#include "Framework/RHI/Public/RHIAdapter.h"
#include "Framework/RHI/Public/RHIBuffer.h"
#include "Framework/RHI/Public/RHICommandList.h"
#include "Framework/RHI/Public/RHIDefinitions.h"
#include "Framework/RHI/Public/RHIPipeline.h"
#include "Framework/RHI/Public/RHIDescriptor.h"
#include "Framework/RHI/Public/RHISampler.h"
#include "Framework/RHI/Public/RHIShader.h"
#include "Framework/RHI/Public/RHISwapChain.h"
#include "Framework/RHI/Public/RHITexture.h"

#include <memory>
#include <string>
#include <string_view>

namespace ShadowEngine
{
    class RHIDevice : public NonCopyable
    {
        public:
            virtual ~RHIDevice() = default;

            virtual bool Initialize(const RHIDeviceDesc& Desc, std::string* ErrorMessage = nullptr) = 0;
            virtual void Finalize() = 0;

            [[nodiscard]] virtual std::string_view GetName() const = 0;
            [[nodiscard]] virtual ERHIShaderFormat GetShaderFormat() const = 0;
            [[nodiscard]] virtual const RHIAdapter* GetAdapter() const = 0;

            virtual std::unique_ptr<RHISwapChain> CreateSwapChain(
                const RHISwapChainDesc& Desc,
                std::string* ErrorMessage = nullptr) = 0;

            virtual std::unique_ptr<RHIShader> CreateShader(
                const RHIShaderDesc& Desc,
                std::string* ErrorMessage = nullptr) = 0;

            virtual std::unique_ptr<RHIPipeline> CreateGraphicsPipeline(
                const RHIGraphicsPipelineDesc& Desc,
                std::string* ErrorMessage = nullptr) = 0;

            virtual std::unique_ptr<RHIPipeline> CreateComputePipeline(
                RHIShader& ComputeShader,
                std::string* ErrorMessage = nullptr) = 0;

            virtual std::unique_ptr<RHIBuffer> CreateVertexBuffer(
                const RHIBufferDesc& Desc,
                std::string* ErrorMessage = nullptr) = 0;

            virtual std::unique_ptr<RHIBuffer> CreateIndexBuffer(
                const RHIBufferDesc& Desc,
                ERHIIndexFormat Format,
                std::string* ErrorMessage = nullptr) = 0;

            virtual std::unique_ptr<RHIBuffer> CreateConstantBuffer(
                uint32 Size,
                std::string* ErrorMessage = nullptr) = 0;

            virtual std::unique_ptr<RHIBuffer> CreateStructuredBuffer(
                uint32 ElementCount,
                uint32 Stride,
                std::string* ErrorMessage = nullptr) = 0;

            virtual std::unique_ptr<RHIBuffer> CreateStorageBuffer(
                uint32 Size,
                uint32 Stride,
                std::string* ErrorMessage = nullptr) = 0;

            virtual bool CreateBufferShaderResourceView(
                RHIBuffer& Buffer,
                uint32 ElementCount,
                uint32 Stride,
                uint32& OutIndex,
                std::string* ErrorMessage = nullptr) = 0;

            virtual bool UpdateBufferShaderResourceView(
                RHIBuffer& Buffer,
                uint32 ElementCount,
                uint32 Stride,
                uint32 Index,
                std::string* ErrorMessage = nullptr) = 0;

            virtual bool CreateBufferUnorderedAccessView(
                RHIBuffer& Buffer,
                uint32 ElementCount,
                uint32 Stride,
                bool bRaw,
                uint32& OutIndex,
                std::string* ErrorMessage = nullptr) = 0;

            virtual bool UpdateBufferUnorderedAccessView(
                RHIBuffer& Buffer,
                uint32 ElementCount,
                uint32 Stride,
                bool bRaw,
                uint32 Index,
                std::string* ErrorMessage = nullptr) = 0;

            virtual std::unique_ptr<RHIBuffer> CreateIndirectBuffer(
                const RHIBufferDesc& Desc,
                std::string* ErrorMessage = nullptr) = 0;

            virtual std::unique_ptr<RHITexture> CreateDepthTexture(
                uint32 Width,
                uint32 Height,
                std::string* ErrorMessage = nullptr) = 0;

            virtual std::unique_ptr<RHITexture> CreateColorTarget(
                uint32 Width,
                uint32 Height,
                ERHIFormat Format,
                std::string* ErrorMessage = nullptr,
                bool bUnorderedAccess = false) = 0;

            virtual std::unique_ptr<RHITexture> CreateCubeTarget(
                uint32 FaceSize,
                std::string* ErrorMessage = nullptr,
                bool bUnorderedAccess = false) = 0;

            virtual std::unique_ptr<RHITexture> CreateTexture(
                const RHITextureDesc& Desc,
                std::string* ErrorMessage = nullptr) = 0;

            virtual std::unique_ptr<RHISampler> CreateSampler(
                std::string* ErrorMessage = nullptr) = 0;

            virtual std::unique_ptr<RHISampler> CreateClampSampler(
                std::string* ErrorMessage = nullptr) = 0;

            virtual std::unique_ptr<RHISampler> CreatePointClampSampler(
                std::string* ErrorMessage = nullptr);

            virtual bool CreateShaderResourceView(
                RHITexture& Texture,
                uint32& OutIndex,
                std::string* ErrorMessage = nullptr) = 0;

            virtual bool UpdateShaderResourceView(
                RHITexture& Texture,
                uint32 Index,
                std::string* ErrorMessage = nullptr) = 0;

            virtual bool CreateUnorderedAccessView(
                RHITexture& Texture,
                uint32& OutIndex,
                std::string* ErrorMessage = nullptr) = 0;

            virtual bool UpdateUnorderedAccessView(
                RHITexture& Texture,
                uint32 Index,
                std::string* ErrorMessage = nullptr) = 0;

            virtual std::unique_ptr<RHICommandList> CreateCommandList(
                std::string* ErrorMessage = nullptr) = 0;

            virtual void SubmitCommandList(RHICommandList& CommandList) = 0;
            virtual void WaitIdle() = 0;
    };
}
